#include "support/testing.h"

#include "app/application.h"
#include "app/command_server.h"
#include "app/setup.h"
#include "app/setup_files.h"
#include "bar/bar_manager.h"
#include "bar/bar_window.h"
#include "config/config.h"
#include "config/widget_files.h"
#include "core/log.h"
#include "qml_types/file_store.h"
#include "win/windows.h"

using testkit::expectLog;

// Doesn't close when it is asked to, like a popup
class StubbornWindow : public QWindow
{
    void closeEvent(QCloseEvent *event) override { event->ignore(); }
};

// Returns 0 if YASB exits when an installer asks it to
int closeForInstaller(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "windows");
    Application app(argc, argv);
    StubbornWindow window;
    const HWND handle = reinterpret_cast<HWND>(window.winId());
    QTimer::singleShot(0, [handle] {
        SendMessageW(handle, WM_QUERYENDSESSION, 0, ENDSESSION_CLOSEAPP);
        SendMessageW(handle, WM_ENDSESSION, TRUE, ENDSESSION_CLOSEAPP);
    });
    QTimer::singleShot(5000, [] { std::_Exit(1); });
    return QGuiApplication::exec();
}

class TestApp : public QObject
{
    Q_OBJECT

    static QVariantMap choices(const QVariantMap &changes = {})
    {
        QVariantMap map = {
            {u"edge"_s, u"top"_s},
            {u"style"_s, u"floating"_s},
            {u"thickness"_s, 40},
            {u"screens"_s, u"*"_s},
            {u"backdrop"_s, true},
            {u"alwaysOnTop"_s, true},
            {u"hideOnFullscreen"_s, true},
            {u"autoHide"_s, u"never"_s},
            {u"reserveSpace"_s, true},
            {u"updateCheck"_s, true},
            {u"autostart"_s, false},
            {u"widgets"_s, QVariantMap{{u"right"_s, QStringList{u"Volume"_s, u"Clock"_s}},
                                       {u"left"_s, QStringList{u"no"_s}},
                                       {u"center"_s, QStringList()}}},
        };
        map.insert(changes);
        return map;
    }

private Q_SLOTS:
    void aCrashIsLogged_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QByteArray>("reason");
        QTest::newRow("wrong address") << u"--crash"_s << "exception 0xc0000005"_ba;
        QTest::newRow("damaged heap") << u"--damage-heap"_s << "exception 0xc0000374"_ba;
        QTest::newRow("abort") << u"--abort"_s << "abort"_ba;
        QTest::newRow("unhandled exception") << u"--throw"_s << "exception 0xe06d7363"_ba;
    }
    void aCrashIsLogged()
    {
        QFETCH(QString, mode);
        QFETCH(QByteArray, reason);
        const testkit::Home home;
        const QString log = home.path(u"yasb.log"_s);
        QProcess::execute(QCoreApplication::applicationFilePath(), {mode, log});
        const QByteArray text = testkit::read(log);
        QCOMPARE(text.count("YASB crashed: "), 1);
        QVERIFY2(text.contains("YASB crashed: " + reason) && text.contains("tst_app.exe+"), text.constData());
    }

    void aFullLogStartsANewFile()
    {
        const testkit::Home home;
        const QString log = home.path(u"yasb.log"_s);
        QCOMPARE(QProcess::execute(QCoreApplication::applicationFilePath(), {u"--fill"_s, log}), 0);
        QVERIFY(QFileInfo(log).size() < 1024 * 1024);
        QVERIFY(QFile::exists(log + u".1"_s));
        QVERIFY(QFile::exists(log + u".5"_s));
        QVERIFY(!QFile::exists(log + u".6"_s));
    }

    void anInstallerCanCloseYasb()
    {
        const testkit::Home home;
        QCOMPARE(QProcess::execute(QCoreApplication::applicationFilePath(), {u"--close"_s}), 0);
    }

    void theSetupOpensForAMissingOr2xConfig()
    {
        using setupfiles::Reason;
        const testkit::Home home;
        QCOMPARE(setupfiles::reason(), Reason::New);
        home.config(u"config.yaml"_s, "watch_stylesheet: true\nbars: {}\n");
        QCOMPARE(setupfiles::reason(), Reason::Upgrade);
        home.config(u"config.yaml"_s, "bars: {}\n");
        QCOMPARE(setupfiles::reason(), std::nullopt);
        home.config(u"config.yaml"_s, "bars: {\n");
        QCOMPARE(setupfiles::reason(), std::nullopt);
    }

    void theSetupsConfigLoadsWithItsLayoutAndTheme_data()
    {
        QTest::addColumn<QString>("style");
        for (const char *style : {"bar", "floating", "islands"})
            QTest::newRow(style) << QString::fromLatin1(style);
    }

    void theSetupsConfigLoadsWithItsLayoutAndTheme()
    {
        QFETCH(const QString, style);
        const testkit::Home home;
        home.widget(u"no"_s, "import QtQuick\nText {}");
        const auto picked = setupfiles::Choices::fromQml(choices({{u"style"_s, style}}));
        QVERIFY(picked);
        QCOMPARE(setupfiles::write(*picked), QString());
        YasbConfig config = config::load();
        const BarConfig &bar = *config.bar(u"yasb-bar"_s);
        QVERIFY(bar.reserveSpace);
        QCOMPARE(bar.layout, style);
        QCOMPARE(bar.theme, u"yasb"_s);
        QCOMPARE(bar.screens, QStringList{u"*"_s});
        QCOMPARE(bar.margin, (style == u"floating"_s ? BarMargin{6, 6, 0, 6} : BarMargin{}));
        // Here, no is the name of a widget and not false
        const QList<std::pair<QString, QStringList>> widgets = {{u"left"_s, {u"no"_s}},
                                                                {u"right"_s, {u"Volume"_s, u"Clock"_s}}};
        QCOMPARE(bar.widgets, widgets);
        QVERIFY(QFile::exists(paths::configDir() + u"/.qmlls.ini"_s));
        QVERIFY(QFile::exists(paths::configDir() + u"/.qmllint.ini"_s));

        // This would move the windows on the real screen
        config.bars.first().second.reserveSpace = false;
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        addImageProviders(&engine);
        BarManager bars(config, &engine);
        bars.createBars();
        QVERIFY(bars.bars().first()->showsItsFile());
        QCOMPARE(testkit::takeAlerts(), QStringList());
    }

    void theSetupKeepsFilesTheUserHas()
    {
        const testkit::Home home;
        const QString layout = home.config(u"layouts/floating.qml"_s, "mine");
        QCOMPARE(setupfiles::write(*setupfiles::Choices::fromQml(choices())), QString());
        QCOMPARE(testkit::read(layout), "mine"_ba);
    }

    void withoutABackdropTheThemeIsOpaque()
    {
        for (const bool backdrop : {true, false}) {
            const testkit::Home home;
            QCOMPARE(setupfiles::write(*setupfiles::Choices::fromQml(choices({{u"backdrop"_s, backdrop}}))), QString());
            QCOMPARE(testkit::read(paths::themesDir() + u"/yasb.qml"_s).contains("Qt.alpha(colors.background, 0.85)"),
                     backdrop);
        }
    }

    void choicesTheSetupCannotUseWriteNothing()
    {
        const testkit::Home home;
        Setup setup(setupfiles::Reason::New);
        for (const QVariantMap &bad : {QVariantMap{{u"edge"_s, u"left"_s}}, QVariantMap{{u"thickness"_s, 0}},
                                       QVariantMap{{u"backdrop"_s, u"yes"_s}},
                                       QVariantMap{{u"widgets"_s, QVariantMap{{u"left"_s, QStringList{u"a b"_s}}}}}}) {
            expectLog(QtCriticalMsg, u"choices it cannot use"_s);
            QVERIFY(!setup.finish(choices(bad)).isEmpty());
        }
        QVERIFY(!QFile::exists(paths::configFile()));
    }

    void theSetupWindowStartsWithChoicesYasbLoads()
    {
        const testkit::Home home;
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        addImageProviders(&engine);
        Setup setup(setupfiles::Reason::New);
        QQmlComponent component(&engine, QUrl::fromLocalFile(paths::qmlDir() + u"/Yasb/Setup/SetupWindow.qml"_s));
        const std::unique_ptr<QObject> window(
            component.createWithInitialProperties({{u"setup"_s, QVariant::fromValue(&setup)}}));
        QVERIFY2(window, qPrintable(component.errorString()));
        QObject *choices = nullptr;
        for (QObject *child : window->findChildren<QObject *>()) {
            if (child->metaObject()->indexOfMethod("toSetup()") >= 0)
                choices = child;
        }
        QVERIFY(choices);
        QVariant value;
        QVERIFY(QMetaObject::invokeMethod(choices, "toSetup", Q_RETURN_ARG(QVariant, value)));
        if (value.canConvert<QJSValue>())
            value = value.value<QJSValue>().toVariant();
        const auto picked = setupfiles::Choices::fromQml(value.toMap());
        QVERIFY(picked);
        QCOMPARE(setupfiles::write(*picked), QString());
        const YasbConfig config = config::load();
        for (const auto &[slot, names] : config.bars.first().second.widgets) {
            for (const QString &name : names)
                QVERIFY2(!widgets::find(name).isEmpty(), qPrintable(name));
        }
    }

    void commandsAreRead_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("screen");
        QTest::newRow("plain") << u"reload"_s << u"reload"_s << QString();
        QTest::newRow("screen") << u"show-bar --screen DELL P2419H (2)"_s << u"show-bar"_s << u"DELL P2419H (2)"_s;
        QTest::newRow("short") << u"hide-bar -s DP-s 1\n"_s << u"hide-bar"_s << u"DP-s 1"_s;
        QTest::newRow("empty") << QString() << QString() << QString();
    }

    void commandsAreRead()
    {
        QFETCH(const QString, text);
        QFETCH(const QString, name);
        QFETCH(const QString, screen);
        QCOMPARE(CommandServer::parse(text), (CommandServer::Command{name, screen}));
    }

    void fileStoreWritesAndReadsBack()
    {
        const testkit::Home home;
        const FileStore store;
        const QString text = u"{\"text\": \"h\u00e9llo \u2713\"}\r\none\ntwo"_s,
                      file = home.path(u"new folder/a.json"_s);
        QVERIFY(store.write(file, text));
        QVERIFY(store.exists(file));
        QCOMPARE(store.read(file), text);
        QCOMPARE(testkit::read(file), text.toUtf8());
        testkit::write(file, "\xef\xbb\xbf{}");
        QCOMPARE(store.read(file), u"{}"_s);
        testkit::write(file, "\xff\xfe\xfa");
        expectLog(QtWarningMsg, u"is not UTF-8"_s);
        QCOMPARE(store.read(file), QString());
        QCOMPARE(store.read(home.path(u"missing"_s)), QString());
        expectLog(QtWarningMsg, u"no path given"_s);
        QVERIFY(!store.write(QString(), text));
        expectLog(QtWarningMsg, u"Could not write"_s);
        QVERIFY(!store.write(home.path(u"new folder"_s), text));
    }

    void fileStorePathsTakeUrlsVariablesAndTheConfigFolder()
    {
        const testkit::Home home;
        const FileStore store;
        const auto native = [](const QString &path) { return QDir::toNativeSeparators(path); };
        qputenv("YASB_TEST_DIR", home.path(u"dir"_s).toUtf8());
        QCOMPARE(store.resolve(u"%YASB_TEST_DIR%\\a.json"_s), native(home.path(u"dir/a.json"_s)));
        QCOMPARE(store.resolve(u"${YASB_TEST_DIR}/$YASB_NOPE"_s), native(home.path(u"dir/$YASB_NOPE"_s)));
        QCOMPARE(store.resolve(QUrl::fromLocalFile(home.path(u"b c.json"_s)).toString()),
                 native(home.path(u"b c.json"_s)));
        QCOMPARE(store.resolve(u"data\\c.json"_s), native(paths::configDir() + u"/data/c.json"_s));
        QCOMPARE(store.resolve(u"~/x"_s), native(QDir::homePath() + u"/x"_s));
        QCOMPARE(store.resolve(u"  "_s), QString());
    }

    void eachAddonHasADataFolder()
    {
        const testkit::Home home;
        const auto folder = [](const QString &file) { return FileStore::dataFolder(paths::configDir() + u'/' + file); };
        const auto files = {u"widgets/mine/mine.qml"_s, u"widgets/amnweb.todo/parts/Row.qml"_s, u"layouts/top.qml"_s,
                            u"config.qml"_s};
        for (const QString &file : files)
            home.config(file, "x");
        QCOMPARE(folder(u"widgets/mine/mine.qml"_s), u"mine"_s);
        QCOMPARE(folder(u"widgets/AMNWEB.todo/parts/Row.qml"_s), u"amnweb.todo"_s);
        QCOMPARE(folder(u"layouts/top.qml"_s), QString());
        QCOMPARE(folder(u"config.qml"_s), QString());
        // An installed config stores the data of its widgets under its ID
        home.config(u"manifest.json"_s, R"({"id": "amnweb.setup"})");
        QCOMPARE(folder(u"widgets/mine/mine.qml"_s), u"amnweb.setup/mine"_s);
        QCOMPARE(folder(u"widgets/amnweb.todo/parts/Row.qml"_s), u"amnweb.todo"_s);
        QCOMPARE(folder(u"layouts/top.qml"_s), u"amnweb.setup"_s);
        home.config(u"manifest.json"_s, R"({"id": "../up"})");
        QCOMPARE(folder(u"layouts/top.qml"_s), QString());
    }

    void aDataFolderIsReachedFromQml()
    {
        const testkit::Home home;
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        const auto dataPath = [&](const QByteArray &name) {
            const QString file = home.widget(u"me.notes"_s, "import QtQml\nimport Yasb\nQtObject {\n id: root\n"
                                                            " property string path: FileStore.dataPath(root, '"
                                                                + name + "')\n}");
            engine.clearComponentCache();
            const std::unique_ptr<QObject> object(QQmlComponent(&engine, QUrl::fromLocalFile(file)).create());
            return object ? object->property("path").toString() : u"no object"_s;
        };
        QCOMPARE(dataPath("sub/a.json"), QDir::toNativeSeparators(home.path(u"local/YASB/data/me.notes/sub/a.json"_s)));
        for (const char *bad : {"", "../a", "/a", "c:a", "x/../../a"}) {
            expectLog(QtWarningMsg, u"is not a file name in the data folder"_s);
            QCOMPARE(dataPath(bad), QString());
        }
    }

    void aLinkedConfigFolderKeepsItsPaths()
    {
        const testkit::Home home;
        const QString link = home.path(u"link"_s), widget = home.widget(u"One"_s, "import QtQuick\nText {}");
        QCOMPARE(QProcess::execute(u"cmd"_s, {u"/c"_s, u"mklink"_s, u"/j"_s, QDir::toNativeSeparators(link),
                                              QDir::toNativeSeparators(paths::configDir())}),
                 0);
        qputenv("YASB_CONFIG_HOME", link.toUtf8());
        // Changes are reported with the path of the link, so the path of the widget has to use it too
        QCOMPARE(widgets::find(u"one"_s), link + u"/widgets/One/One.qml"_s);
        QCOMPARE(FileStore::dataFolder(widgets::find(u"one"_s)), u"One"_s);
        RemoveDirectoryW(win::wide(QDir::toNativeSeparators(link)));
        QVERIFY(QFile::exists(widget));
    }
};

int main(int argc, char *argv[])
{
    // Some tests start this program again for things they can't do in their own process
    if (argc == 2 && qstrcmp(argv[1], "--close") == 0)
        return closeForInstaller(argc, argv);
    const QByteArray mode = argc == 3 ? argv[1] : "";
    if (mode.startsWith("--"))
        logging::start(QString::fromLocal8Bit(argv[2]), u"Test"_s);
    if (mode == "--crash") {
        volatile int *nowhere = nullptr;
        *nowhere = 1;
    } else if (mode == "--damage-heap") {
        // A large block, because Windows doesn't notice it at once for a small one
        void *memory = HeapAlloc(GetProcessHeap(), 0, 40'000);
        HeapFree(GetProcessHeap(), 0, memory);
        HeapFree(GetProcessHeap(), 0, memory);
    } else if (mode == "--abort") {
        // The debug runtime would show a message box
        _set_abort_behavior(0, _WRITE_ABORT_MSG);
        std::abort();
    } else if (mode == "--throw") {
        throw std::runtime_error("nobody catches this");
    } else if (mode == "--fill") {
        for (int line = 0; line < 70; ++line)
            qInfo().noquote() << QString(100'000, u'x');
        return 0;
    }
    return testkit::run<TestApp>(argc, argv);
}
#include "tst_app.moc"
