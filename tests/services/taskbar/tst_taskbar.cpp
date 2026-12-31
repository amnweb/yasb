#include "support/testing.h"

#include "bar/bar_manager.h"
#include "bar/bar_window.h"
#include "services/taskbar/jump_list.h"
#include "services/taskbar/taskbar_apps.h"
#include "services/windows/app_id.h"
#include "services/windows/start_menu.h"

#include <QQuickItem>

#include <shlobj_core.h>
#include <winrt/base.h>

#include <atomic>
#include <semaphore>

namespace {

const QString BIN = u"explorer:::{645FF040-5081-101B-9F08-00AA002F954E}"_s;

HWND handle(int number)
{
    return reinterpret_cast<HWND>(qintptr(number));
}

OpenWindow window(int number, const QString &title, const QString &app)
{
    return {.handle = handle(number),
            .appId = u"path:C:\\%1.exe"_s.arg(app),
            .title = title,
            .className = u"Window"_s,
            .processId = 1,
            .program = u"C:\\%1.exe"_s.arg(app)};
}

// Returns the apps as "id: window window". Pinned apps have a star.
QStringList shown(const TaskbarApps &apps)
{
    QStringList lines;
    for (const QVariant &value : apps.apps()) {
        const QVariantMap app = value.toMap();
        QString line = app[u"id"_s].toString().section(u'\\', -1).chopped(4)
                       + (app[u"pinned"_s].toBool() ? u"*:"_s : u":"_s);
        for (const QVariant &entry : app[u"windows"_s].toList())
            line += u' ' + entry.toMap()[u"hwnd"_s].toString();
        lines.append(line);
    }
    return lines;
}

QVariantMap firstWindow(const TaskbarApps &apps, int app)
{
    return apps.apps()[app].toMap()[u"windows"_s].toList()[0].toMap();
}

QStringList offered(const QString &appId)
{
    QStringList lines;
    for (const QVariant &value : JumpList::read(appId, {}, 0).items) {
        const QVariantMap item = value.toMap();
        lines.append(item[u"kind"_s].toString() + u'|' + item[u"target"_s].toString() + u'|'
                     + item[u"arguments"_s].toString());
    }
    return lines;
}

bool makeShortcut(const QString &path, const QString &target, const QString &arguments, const QString &appId = {})
{
    QDir().mkpath(QFileInfo(path).path());
    winrt::com_ptr<IShellLinkW> link;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(link.put()))))
        return false;
    link->SetPath(win::wide(target));
    link->SetArguments(win::wide(arguments));
    if (!appId.isEmpty()) {
        const PROPERTYKEY key{{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 5};
        PROPVARIANT value{};
        value.vt = VT_LPWSTR;
        value.pwszVal = const_cast<wchar_t *>(win::wide(appId));
        const auto store = link.as<IPropertyStore>();
        store->SetValue(key, value);
        store->Commit();
    }
    return SUCCEEDED(link.as<IPersistFile>()->Save(win::wide(QDir::toNativeSeparators(path)), TRUE));
}

// Simulates a call to Windows that blocks until goOn() is called
class Hanging
{
public:
    void wait()
    {
        ++m_calls;
        m_go.acquire();
    }
    void goOn(int calls) { m_go.release(calls); }
    int calls() const { return m_calls; }

private:
    std::counting_semaphore<> m_go{0};
    std::atomic_int m_calls = 0;
};

} // namespace

// Uses its own windows and pinned apps, so that these tests don't change the ones on this PC
class TestTaskbar : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
        qputenv("APPDATA", m_home.path(u"roaming"_s).toUtf8());
        qputenv("PROGRAMDATA", m_home.path(u"all"_s).toUtf8());
        QVERIFY(testkit::write(m_program, ""));
        QVERIFY(makeShortcut(m_menu + u"Editor/My Editor.lnk"_s, m_program, u"--new"_s));
        QVERIFY(makeShortcut(m_menu + u"Editor/Uninstall.lnk"_s, m_program, u"--uninstall"_s));
        QVERIFY(makeShortcut(m_menu + u"Steam.lnk"_s, m_program, {}, u"Valve.Steam.Client"_s));
    }
    void init()
    {
        QFile::remove(pinsFile());
        const QByteArray saved = R"({"pinned_apps": {"path:C:\\terminal.exe": {"title": "Terminal"},
            "path:C:\\outlook.exe": {"title": "Outlook"}, "path:C:\\gone.exe": {"title": "Not in the order"}},
            "pinned_order": ["path:C:\\terminal.exe", "path:C:\\outlook.exe", "path:C:\\unknown.exe"]})";
        QVERIFY(testkit::write(pinsFile(), saved));
        m_tracker = std::make_unique<WindowTracker>();
        m_pins = std::make_unique<TaskbarPins>();
        m_tracker->put(window(11, u"Inbox - Outlook"_s, u"outlook"_s));
    }
    void cleanup()
    {
        m_pins.reset();
        m_tracker.reset();
    }

    void pinnedAppsComeFirstWithTheirWindows()
    {
        TaskbarApps apps;
        QSignalSpy changes(&apps, &TaskbarApps::appsChanged);
        m_tracker->put(window(12, u"Downloads"_s, u"explorer"_s));
        m_tracker->put(window(13, u"Calendar - Outlook"_s, u"outlook"_s));
        QCOMPARE(shown(apps), QStringList({u"terminal*:"_s, u"outlook*: 11 13"_s, u"explorer: 12"_s}));
        QCOMPARE(changes.size(), 2);
        // Nothing has changed
        m_tracker->put(window(13, u"Calendar - Outlook"_s, u"outlook"_s));
        QCOMPARE(changes.size(), 2);
        QCOMPARE(apps.apps()[1].toMap()[u"name"_s], u"Outlook"_s);
        QCOMPARE(apps.apps()[2].toMap()[u"name"_s], QString());
        QVERIFY(firstWindow(apps, 1)[u"icon"_s].toString().startsWith(u"image://icon/window/11/"_s));
        m_tracker->remove(handle(11));
        m_tracker->remove(handle(13));
        m_tracker->remove(handle(12));
        QCOMPARE(shown(apps), QStringList({u"terminal*:"_s, u"outlook*:"_s}));
    }

    void theSettingsLeaveWindowsOut()
    {
        OpenWindow notepad = window(12, u"Untitled"_s, u"notepad"_s), dialog = window(13, u"Properties"_s, u"dialog"_s),
                   mail = window(14, u"Mail"_s, u"mail"_s);
        notepad.className = u"Notepad"_s;
        dialog.canMinimize = false;
        mail.cloaked = true;
        for (const OpenWindow &open : {notepad, dialog, mail, window(16, u"   "_s, u"blank"_s)})
            m_tracker->put(open);
        const QStringList all{u"terminal*:"_s, u"outlook*: 11"_s, u"notepad: 12"_s, u"mail: 14"_s};
        TaskbarApps apps;
        QCOMPARE(shown(apps), all);
        apps.setStrictFiltering(false);
        QCOMPARE(shown(apps).size(), 5);
        apps.setStrictFiltering(true);
        apps.setOnlyVisible(true);
        QCOMPARE(shown(apps), all.first(3));
        apps.setOnlyVisible(false);
        apps.setIgnoreClasses({u"Notepad"_s});
        apps.setIgnoreTitles({u"Mail"_s});
        QCOMPARE(shown(apps), all.first(2));
        apps.setIgnoreClasses({});
        apps.setIgnoreTitles({});
        apps.setIgnoreProcesses({u"notepad.exe"_s});
        QCOMPARE(shown(apps), QStringList({all[0], all[1], all[3]}));
        // If there is no screen with this name, all windows are shown
        apps.setIgnoreProcesses({});
        apps.setScreenName(u"None"_s);
        QCOMPARE(shown(apps), all);
    }

    void aWindowsStateIsShown()
    {
        TaskbarApps apps;
        OpenWindow outlook = window(11, u"Sent - Outlook"_s, u"outlook"_s);
        outlook.flashing = outlook.minimized = true;
        m_tracker->put(outlook);
        QVariantMap entry = firstWindow(apps, 1);
        QCOMPARE(entry[u"title"_s], u"Sent - Outlook"_s);
        QVERIFY(entry[u"flashing"_s].toBool() && entry[u"minimized"_s].toBool() && !entry[u"active"_s].toBool());
        // The data for QML
        QCOMPARE(entry.keys(),
                 QStringList({u"active"_s, u"appId"_s, u"canMinimize"_s, u"className"_s, u"cloaked"_s, u"flashing"_s,
                              u"hwnd"_s, u"icon"_s, u"minimized"_s, u"process"_s, u"title"_s}));
    }

    void pinsMoveAndAreSaved()
    {
        TaskbarApps apps;
        m_tracker->put(window(12, u"Downloads"_s, u"files"_s));
        apps.move(u"path:C:\\outlook.exe"_s, 0);
        QCOMPARE(shown(apps), QStringList({u"outlook*: 11"_s, u"terminal*:"_s, u"files: 12"_s}));
        apps.pin(u"path:C:\\files.exe"_s, 1);
        QCOMPARE(shown(apps), QStringList({u"outlook*: 11"_s, u"files*: 12"_s, u"terminal*:"_s}));
        QCOMPARE(m_pins->pin(u"path:C:\\files.exe"_s).title, u"Downloads"_s);
        apps.unpin(u"path:C:\\terminal.exe"_s);
        // An app that isn't open can't be pinned
        apps.pin(u"path:C:\\other.exe"_s);
        const QStringList expected{u"path:C:\\outlook.exe"_s, u"path:C:\\files.exe"_s};
        QCOMPARE(m_pins->ids(), expected);
        QCOMPARE(TaskbarPins().ids(), expected);
        const QJsonObject saved = QJsonDocument::fromJson(testkit::read(pinsFile())).object();
        QCOMPARE(saved.keys(), QStringList({u"pinned_apps"_s, u"pinned_order"_s}));
        QCOMPARE(saved[u"pinned_apps"_s][u"path:C:\\outlook.exe"_s][u"title"_s].toString(), u"Outlook"_s);
    }

    void aPinGetsTheAppsShortcut()
    {
        testkit::failOnWarnings();
        OpenWindow editor = window(20, u"notes.txt - My Editor"_s, u"editor"_s);
        editor.program = QDir::toNativeSeparators(m_program);
        editor.appId = u"path:"_s + editor.program;
        m_pins->add(editor, -1);
        // The app is pinned immediately, and its shortcut is added later
        QCOMPARE(m_pins->ids().last(), editor.appId);
        QTRY_VERIFY(!m_pins->pin(editor.appId).shortcut.isEmpty());
        const TaskbarPins::Pin pin = m_pins->pin(editor.appId);
        QCOMPARE(pin.title, u"My Editor"_s);
        QCOMPARE(pin.shortcut, QDir::toNativeSeparators(m_menu + u"Editor/My Editor.lnk"_s));
        QCOMPARE(m_pins->icon(editor.appId), IconSource::file(pin.shortcut));
        OpenWindow steam = editor;
        steam.appId = u"aumid:Valve.Steam.Client"_s;
        m_pins->add(steam, 0);
        QTRY_COMPARE(m_pins->pin(steam.appId).title, u"Steam"_s);
        QCOMPARE(m_pins->ids().first(), steam.appId);

        // The program with the arguments from the shortcut, followed by the additional ones
        const QString folder = QDir::toNativeSeparators(QFileInfo(m_program).path());
        QCOMPARE(commandOf(editor.appId, u"file.txt"_s),
                 (TaskbarPins::Command{editor.program, u"--new file.txt"_s, folder}));
        QCOMPARE(commandOf(steam.appId, {}), (TaskbarPins::Command{m_pins->pin(steam.appId).shortcut, {}, {}}));
        QCOMPARE(commandOf(steam.appId, u"-silent"_s), (TaskbarPins::Command{editor.program, u"-silent"_s, folder}));
    }

    void anAppWithoutAPinOpensToo()
    {
        QCOMPARE(commandOf(u"aumid:Family!App"_s, u"-p {1}"_s),
                 (TaskbarPins::Command{u"shell:AppsFolder\\Family!App"_s, u"-p {1}"_s, {}}));
        QCOMPARE(commandOf(u"explorer:C:\\Folder"_s, {}), (TaskbarPins::Command{u"C:\\Folder"_s, {}, {}}));
        QCOMPARE(commandOf(BIN, {}).target, BIN.sliced(9));
        const QString program = QDir::toNativeSeparators(m_program);
        QCOMPARE(commandOf(u"path:%1|devmgmt.msc /s"_s.arg(program), {}).arguments, u"devmgmt.msc /s"_s);
        QCOMPARE(commandOf(u"path:C:\\terminal.exe"_s, {}), TaskbarPins::Command());
        QCOMPARE(commandOf(u"window:99"_s, {}), TaskbarPins::Command());
    }

    void appIdsStayTheSameAfterAnUpdate()
    {
        QCOMPARE(programPaths(uR"(C:\Discord\app-1.0.9\Discord.exe)"_s).last(), uR"(c:\discord\discord.exe)"_s);
        QCOMPARE(programPaths(uR"(C:\scoop\apps\zed\1.2.3\zed.exe)"_s).last(), uR"(c:\scoop\apps\zed\zed.exe)"_s);
        QCOMPARE(programPaths(uR"(C:\Other\1.2.3\other.exe)"_s).size(), 1);
        const AppId id = AppId::parse(u"path:C:\\Windows\\mmc.exe|\"C:\\a.msc\" /s"_s);
        QCOMPARE(id.kind, AppId::Program);
        QCOMPARE(id.value, uR"(C:\Windows\mmc.exe)"_s);
        QCOMPARE(id.arguments, u"\"C:\\a.msc\" /s"_s);
        QVERIFY(AppId::parse(BIN).isRecycleBin());
    }

    void onlyTheActiveWindowIsActive()
    {
        OpenWindow second = window(12, u"Second"_s, u"second"_s);
        second.active = true;
        m_tracker->put(second);
        OpenWindow first = window(11, u"First"_s, u"first"_s);
        first.flashing = true;
        m_tracker->put(first);
        QSignalSpy changes(m_tracker.get(), &WindowTracker::changed);
        m_tracker->shellMessage(HSHELL_WINDOWACTIVATED, handle(11));
        QVERIFY(m_tracker->find(handle(11))->active && !m_tracker->find(handle(11))->flashing);
        QVERIFY(!m_tracker->find(handle(12))->active);
        QCOMPARE(changes.size(), 1);
    }

    void aWindowFollowsWhatWindowsTells()
    {
        const auto known = [this] { return *m_tracker->find(handle(11)); };
        m_tracker->shellMessage(HSHELL_FLASH, handle(11));
        QVERIFY(known().flashing);
        m_tracker->windowEvent(EVENT_SYSTEM_MINIMIZESTART, handle(11));
        QVERIFY(known().minimized);
        // A tiling window manager can activate a window that it has just minimized
        m_tracker->shellMessage(HSHELL_WINDOWACTIVATED, handle(11));
        QVERIFY(known().active && known().minimized && !known().flashing);
        m_tracker->windowEvent(EVENT_SYSTEM_MINIMIZEEND, handle(11));
        QVERIFY(!known().minimized);
        m_tracker->shellMessage(HSHELL_WINDOWDESTROYED, handle(11));
        QVERIFY(m_tracker->windows().isEmpty());
        // A window that isn't on the taskbar, and one that no longer exists
        m_tracker->shellMessage(HSHELL_WINDOWCREATED, handle(11));
        QVERIFY(m_tracker->windows().isEmpty());
    }

    // If the app lookup hangs, the window is shown with an unknown app, and other windows aren't delayed
    void testHangingExplorer()
    {
        const auto explorer = std::make_shared<Hanging>();
        m_tracker.reset();
        m_tracker = std::make_unique<WindowTracker>([explorer](const OpenWindow &open) {
            if (open.title == u"Folder"_s)
                explorer->wait();
            return u"path:C:\\%1.exe"_s.arg(open.title);
        });
        TaskbarApps apps;
        const auto unknown = [](int number, const QString &title) {
            OpenWindow open = window(number, title, u"any"_s);
            open.appId.clear();
            return open;
        };
        const auto idOf = [this](int number) { return m_tracker->find(handle(number))->appId; };
        QElapsedTimer time;
        time.start();
        m_tracker->put(unknown(21, u"Folder"_s));
        m_tracker->put(unknown(22, u"Notes"_s));
        QCOMPARE_LT(time.elapsed(), 400);
        QCOMPARE(shown(apps).size(), 2);
        QTRY_COMPARE(shown(apps).size(), 3);
        QCOMPARE(shown(apps).last(), u"Notes: 22"_s);
        // A changed title doesn't start another lookup
        m_tracker->put(unknown(21, u"Folder"_s));
        OpenWindow renamed = unknown(21, u"Other folder"_s);
        m_tracker->put(renamed);
        QTRY_COMPARE(shown(apps).size(), 4);
        QCOMPARE(idOf(21), u"window:21"_s);
        QCOMPARE(explorer->calls(), 1);
        explorer->goOn(1);
        QTRY_COMPARE(idOf(21), u"path:C:\\Folder.exe"_s);
    }

    // Prelaunched windows of UWP apps are not shown
    void testWindowWithoutApp()
    {
        m_tracker.reset();
        m_tracker = std::make_unique<WindowTracker>([](const OpenWindow &) { return QString(); });
        OpenWindow open = window(21, u"Calculator"_s, u"any"_s);
        open.appId.clear();
        m_tracker->put(open);
        QVERIFY(m_tracker->windows().isEmpty());
        QTRY_VERIFY(m_tracker->find(handle(21)) == nullptr);
    }

    // If Explorer hangs, the menu opens with the last known items
    void testHangingMenu()
    {
        const auto explorer = std::make_shared<Hanging>();
        TaskbarApps apps([explorer](const QString &, const std::optional<OpenWindow> &, int) {
            explorer->wait();
            return JumpList{u"Mail"_s, {u"folder %1"_s.arg(explorer->calls())}};
        });
        const QString id = u"path:C:\\mail.exe"_s;
        QSignalSpy read(&apps, &TaskbarApps::jumpListRead);
        const auto items = [&read] { return read.last()[1].toMap()[u"items"_s].toList(); };
        explorer->goOn(1);
        apps.readJumpList(id);
        QVERIFY(read.wait());
        QCOMPARE(read.first()[0], id);
        QCOMPARE(read.first()[1].toMap()[u"name"_s], u"Mail"_s);
        QCOMPARE(items(), QVariantList{u"folder 1"_s});

        for (int click = 0; click < 5; ++click)
            apps.readJumpList(id);
        QVERIFY(read.wait());
        QCOMPARE(items(), QVariantList{u"folder 1"_s});
        QCOMPARE(read.size(), 2);
        // The five clicks started only one read
        QCOMPARE(explorer->calls(), 2);
        explorer->goOn(1);
        QTRY_COMPARE(apps.jumpList(id)[u"items"_s].toList(), QVariantList{u"folder 2"_s});
        explorer->goOn(9);
    }

    void aPinnedRecycleBinShowsWhetherItIsFull()
    {
        const QString icon = m_pins->icon(BIN).url(0);
        QVERIFY2(icon == u"image://icon/stock/31/0"_s || icon == u"image://icon/stock/32/0"_s, qPrintable(icon));
        const QVariantMap item = TaskbarApps().jumpList(BIN)[u"items"_s].toList().first().toMap();
        QCOMPARE(item.keys(), QStringList({u"bytes"_s, u"items"_s, u"kind"_s}));
    }

    void browsersAndEditorsOfferNewWindows()
    {
        const QString edge = uR"(path:C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe)"_s;
        QCOMPARE(offered(edge), QStringList({u"window|%1|"_s.arg(edge), u"private|%1|--inprivate"_s.arg(edge)}));
        QCOMPARE(offered(u"aumid:308046B0AF4A39CB"_s),
                 QStringList(
                     {u"window|aumid:308046B0AF4A39CB|"_s, u"private|aumid:308046B0AF4A39CB;PrivateBrowsingAUMID|"_s}));
        QCOMPARE(offered(uR"(path:C:\Code\Code.exe)"_s), QStringList({uR"(window|path:C:\Code\Code.exe|-n)"_s}));
        QCOMPARE(offered(uR"(path:C:\Windows\System32\mspaint.exe)"_s), QStringList());
    }

    void terminalProfilesHaveTheirIcons()
    {
        const QString package = u"Microsoft.WindowsTerminalPreview_8wekyb3d8bbwe"_s;
        const QString state = m_home.path(u"local/Packages/%1/LocalState"_s.arg(package));
        QVERIFY(testkit::write(state + u"/settings.json"_s, testkit::read(TEST_DATA "/terminal_settings.json")));
        const QVariantList items = JumpList::read(u"aumid:%1!App"_s.arg(package), {}, 0).items;
        QCOMPARE(items.size(), 4);
        const auto field = [&items](int item, const QString &name) { return items[item].toMap()[name].toString(); };
        QCOMPARE(field(0, u"text"_s), u"PowerShell // Preview"_s);
        QCOMPARE(field(0, u"arguments"_s), u"-p {1}"_s);
        QCOMPARE(field(0, u"icon"_s), QUrl::fromLocalFile(state + u"/shell.png"_s).toString());
        QCOMPARE(field(1, u"iconText"_s), u"🐧"_s);
        QVERIFY(!items[2].toMap().contains(u"icon"_s) && !items[2].toMap().contains(u"iconText"_s));
        QCOMPARE(field(3, u"icon"_s),
                 QUrl::fromLocalFile(m_home.path(u"local/Packages/%1/RoamingState/git.ico"_s.arg(package))).toString());
    }

    void theWidgetShowsAButtonPerAppOrPerWindow()
    {
        testkit::failOnWarnings();
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        addImageProviders(&engine);
        BarManager manager(config::validate(YamlValue::parse("bars: {a: {widgets: {center: [Taskbar]}}}")), &engine);
        manager.createBars();
        QQuickItem *buttons = nullptr;
        QTRY_VERIFY((buttons = testkit::named(manager.bars().first()->contentItem(), u"buttons"_s)) != nullptr);
        QObject *settings = nullptr;
        for (const QQuickItem *parent = buttons; parent != nullptr && settings == nullptr;
             parent = parent->parentItem())
            settings = parent->property("settings").value<QObject *>();
        QVERIFY(settings != nullptr);
        // Without animations, the buttons don't move while the test clicks them
        QVERIFY(settings->setProperty("animation", false));
        m_tracker->put(window(12, u"Calendar - Outlook"_s, u"outlook"_s));
        m_tracker->put(window(13, u"Downloads"_s, u"files"_s));
        QTRY_COMPARE(buttons->property("count").toInt(), 3);

        // A right-click reads the jump list and then opens the menu
        QObject *taskbar = nullptr;
        for (QQuickItem *parent = buttons; parent != nullptr && taskbar == nullptr; parent = parent->parentItem()) {
            if (parent->property("menuButton").isValid())
                taskbar = parent;
        }
        QVERIFY(taskbar != nullptr);
        const auto outlook = [buttons]() -> QQuickItem * {
            for (QQuickItem *button : buttons->childItems()) {
                if (button->property("key") == u"path:C:\\outlook.exe"_s && button->width() > 0)
                    return button;
            }
            return nullptr;
        };
        QTRY_VERIFY(outlook() != nullptr);
        const auto place = [&outlook] {
            return outlook()->mapToScene(QPointF(outlook()->width() / 2, outlook()->height() / 2)).toPoint();
        };
        // Wait until the bar has centered the widget. Outlook is the middle one of three buttons.
        QTRY_COMPARE(place().x(), buttons->window()->width() / 2);
        QTest::mouseMove(buttons->window(), place());
        QTest::mouseClick(buttons->window(), Qt::RightButton, {}, place());
        QTRY_VERIFY(taskbar->property("menu").value<QObject *>() != nullptr);
        const QVariantList entries = taskbar->property("menu").value<QObject *>()->property("entries").toList();
        QCOMPARE(entries.first().toMap()[u"text"_s], u"Outlook"_s);
        QCOMPARE(entries.last().toMap()[u"action"_s], u"close"_s);

        QVERIFY(settings->setProperty("grouping", false));
        QTRY_COMPARE(buttons->property("count").toInt(), 4);
    }

private:
    TaskbarPins::Command commandOf(const QString &id, const QString &arguments) const
    {
        return TaskbarPins::Command::of(id, m_pins->pin(id), arguments);
    }
    static QString pinsFile() { return paths::appData(u"services/taskbar/pins.json"_s); }

    testkit::Home m_home;
    const QString m_program = m_home.path(u"programs/editor.exe"_s);
    const QString m_menu = m_home.path(u"roaming/Microsoft/Windows/Start Menu/Programs/"_s);
    std::unique_ptr<WindowTracker> m_tracker;
    std::unique_ptr<TaskbarPins> m_pins;
};

YASB_TEST(TestTaskbar)
#include "tst_taskbar.moc"
