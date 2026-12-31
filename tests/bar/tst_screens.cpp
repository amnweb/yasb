#include "support/testing.h"

#include "bar/bar_manager.h"
#include "bar/bar_window.h"

#include <QQuickItem>

namespace {

// Two screens, and only the primary one has a bar
constexpr char SCREENS[] = R"({"screens": [
    {"name": "left", "x": 0, "y": 0, "width": 1920, "height": 1080, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1},
    {"name": "right", "x": 1920, "y": 0, "width": 1280, "height": 1024, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}
]})";
const QPoint ON_THE_RIGHT(2500, 500);

} // namespace

class TestScreens : public QObject
{
    Q_OBJECT

    testkit::Home m_home;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<BarManager> m_manager;

    // Shows a bar with this widget and returns the widget
    QQuickItem *show(const QString &widget)
    {
        const QString yaml = u"bars: {a: {screens: [primary], widgets: {left: [%1]}}}"_s.arg(widget);
        m_manager = std::make_unique<BarManager>(config::validate(YamlValue::parse(yaml.toUtf8())), m_engine.get());
        m_manager->createBars();
        QQuickItem *item = nullptr;
        const auto loaded = [&] {
            item = testkit::findWidget(m_manager->bars().first()->contentItem(), widget);
            return item != nullptr;
        };
        return m_manager->bars().size() == 1 && QTest::qWaitFor(loaded) ? item : nullptr;
    }

    void press() { m_manager->hotkeys().press(*win::parseHotkey(u"ctrl+alt+shift+f23"_s)); }

private Q_SLOTS:
    void init()
    {
        QCOMPARE(QGuiApplication::screens().size(), 2);
        m_engine = std::make_unique<QQmlEngine>();
        m_engine->addImportPath(paths::qmlDir());
        addImageProviders(m_engine.get());
        QCursor::setPos(ON_THE_RIGHT);
    }

    void cleanup()
    {
        m_manager.reset();
        m_engine.reset();
    }

    void aHotkeyTellsItsScreen_data()
    {
        QTest::addColumn<QString>("expected");
        QTest::newRow("cursor") << u"right"_s;
        QTest::newRow("primary") << u"left"_s;
    }

    void aHotkeyTellsItsScreen()
    {
        QFETCH(const QString, expected);
        m_home.widget(u"Keys"_s, "import QtQuick\nimport Yasb\nText {\n"
                                 "    property string pressedOn\n    property Item bar: null\n"
                                 "    Hotkey { keys: 'ctrl+alt+shift+f23'; screen: '"
                                     + QByteArray(QTest::currentDataTag())
                                     + "'; onActivated: screenName => pressedOn = screenName }\n}");
        QQuickItem *keys = show(u"Keys"_s);
        QVERIFY(keys != nullptr);
        press();
        QCOMPARE(keys->property("pressedOn").toString(), expected);
    }

    void aPopupOpensOnAScreenWithoutABar_data()
    {
        QTest::addColumn<QString>("screen");
        for (const char *widget : {"QuickLaunch", "Launchpad", "WindowSwitcher", "Wallpapers"}) {
            QTest::addRow("%s, cursor", widget) << u"right"_s;
            QTest::addRow("%s, primary", widget) << u"left"_s;
        }
    }

    void aPopupOpensOnAScreenWithoutABar()
    {
        QFETCH(const QString, screen);
        const QStringList tag = QString::fromUtf8(QTest::currentDataTag()).split(u", "_s);
        const QString text =
            u"import Yasb.Widgets\n%1 { settings { hotkey: 'ctrl+alt+shift+f23'; hotkeyScreen: '%2' } }"_s.arg(tag[0],
                                                                                                               tag[1]);
        m_home.widget(tag[0], text.toUtf8());
        QVERIFY(show(tag[0]) != nullptr);
        const auto shown = [] {
            QWindowList windows = QGuiApplication::topLevelWindows();
            windows.removeIf([](const QWindow *window) { return !window->isVisible(); });
            return windows;
        };
        const QWindowList before = shown();
        // WindowSwitcher only opens when it knows the open windows, which are read in the background
        const auto opened = [&] {
            press();
            return shown().size() > before.size();
        };
        QVERIFY(QTest::qWaitFor(opened));
        for (const QWindow *window : shown()) {
            if (before.contains(window))
                continue;
            // The popup is in the middle of the screen
            QCOMPARE(window->screen()->name(), screen);
            QCOMPARE_LE(qAbs(window->geometry().center().x() - window->screen()->geometry().center().x()), 1);
        }
    }
};

int main(int argc, char *argv[])
{
    // Qt reads the screens from a file. The path is relative, because Qt splits the text at colons.
    QTemporaryDir folder;
    QDir::setCurrent(folder.path());
    if (!testkit::write(u"screens.json"_s, SCREENS))
        return 1;
    const int result = testkit::run<TestScreens>(argc, argv, "offscreen:configfile=screens.json");
    QDir::setCurrent(QDir::tempPath());
    return result;
}

#include "tst_screens.moc"
