#include "support/testing.h"
#include "win/system/process.h"
#include "win/window/desktop.h"
#include "win/window/region.h"
#include "win/window/window_actions.h"

#include <QScreen>

namespace {

constexpr wchar_t CLASS[] = L"YasbTestWindow";
// The same name as the class of the desktop. This works because window classes belong to a process.
constexpr wchar_t SHELL_CLASS[] = L"WorkerW";

// The commands sent to the windows. They are not executed, so that the focus doesn't change during the tests.
QList<std::pair<HWND, WPARAM>> commands;

LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message != WM_SYSCOMMAND)
        return DefWindowProcW(window, message, wParam, lParam);
    commands.append({window, wParam & 0xFFF0});
    return 0;
}

} // namespace

class TestWinWindow : public QObject
{
    Q_OBJECT

    QList<HWND> m_windows;

    HWND make(const wchar_t *title = L"YASB test", DWORD style = WS_POPUP, HWND parent = nullptr,
              const wchar_t *name = CLASS)
    {
        // Visible windows are fully transparent
        const DWORD kind = style & WS_CHILD ? 0 : WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        const HWND window = CreateWindowExW(kind, name, title, style, 0, 0, 50, 50, parent, nullptr,
                                            GetModuleHandleW(nullptr), nullptr);
        if (kind != 0)
            SetLayeredWindowAttributes(window, 0, 0, LWA_ALPHA);
        m_windows.append(window);
        return window;
    }

private Q_SLOTS:
    void initTestCase()
    {
        for (const wchar_t *name : {CLASS, SHELL_CLASS}) {
            const WNDCLASSW kind{.lpfnWndProc = handle, .hInstance = GetModuleHandleW(nullptr), .lpszClassName = name};
            QVERIFY2(RegisterClassW(&kind), qPrintable(win::errorText()));
        }
    }

    void cleanup()
    {
        // Destroy owned windows first
        while (!m_windows.isEmpty())
            DestroyWindow(m_windows.takeLast());
        commands.clear();
    }

    void aWindowIsRead()
    {
        // Longer than any fixed buffer
        const QString title = u"Čaj \u8336 "_s + QString(600, u'x');
        const HWND window = make(win::wide(title));
        QVERIFY(window != nullptr);
        QCOMPARE(win::windowTitle(window), title);
        QCOMPARE(win::className(window), QString::fromWCharArray(CLASS));
        QCOMPARE(win::windowProcess(window), GetCurrentProcessId());
        QCOMPARE(win::processId(window), GetCurrentProcessId());
        QVERIFY(!win::isCloaked(window));
        QVERIFY(!win::isShellWindow(window));
        QVERIFY(win::isShellWindow(make(L"", WS_POPUP, nullptr, SHELL_CLASS)));
    }

    // A window can be closed at any time while YASB is using it
    void aClosedWindow()
    {
        const HWND window = make();
        DestroyWindow(window);
        m_windows.clear();
        QCOMPARE(win::windowTitle(window), QString());
        QCOMPARE(win::className(window), QString());
        QCOMPARE(win::windowProcess(window), DWORD(0));
        QVERIFY(!win::isCloaked(window));
        QVERIFY(!win::isShellWindow(window));
        QVERIFY(!win::canMinimize(window));
        QCOMPARE(win::ownerWindow(window), window);
        QVERIFY(!win::topLevelWindows().contains(window));
    }

    void onlyTopLevelWindowsAreListed()
    {
        const HWND window = make(), child = make(L"", WS_CHILD, window);
        const auto listed = win::topLevelWindows();
        QVERIFY(listed.contains(window));
        QVERIFY(!listed.contains(child));
    }

    void theWindowOfAProcess()
    {
        const DWORD own = GetCurrentProcessId();
        make(L"Hidden");
        ShowWindow(make(L""), SW_SHOWNOACTIVATE);
        QCOMPARE(win::processWindow(own), nullptr);
        const HWND window = make(L"Shown");
        ShowWindow(window, SW_SHOWNOACTIVATE);
        QCOMPARE(win::processWindow(own), window);
    }

    void aDialogBelongsToItsOwner()
    {
        const HWND window = make(), dialog = make(L"Dialog", WS_POPUP, window), button = make(L"", WS_CHILD, dialog);
        QCOMPARE(win::ownerWindow(window), window);
        QCOMPARE(win::ownerWindow(dialog), window);
        QCOMPARE(win::ownerWindow(button), window);
        QCOMPARE(win::activeWindowOf(window), window);
        QVERIFY(!win::isInFront(window));
    }

    void windowsThatCanBeMinimized()
    {
        const HWND window = make(L"", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX);
        QVERIFY(win::canMinimize(window));
        EnableWindow(window, FALSE);
        QVERIFY(!win::canMinimize(window));
        QVERIFY(!win::canMinimize(make()));
    }

    void windowsAreAsked()
    {
        const HWND window = make(), dialog = make(L"Dialog", WS_POPUP, window);
        win::minimizeWindow(window);
        win::restoreWindow(window);
        QTRY_COMPARE(commands, (QList<std::pair<HWND, WPARAM>>{{window, SC_MINIMIZE}, {window, SC_RESTORE}}));
        commands.clear();
        win::closeWindow(dialog);
        QTRY_COMPARE(commands, (QList<std::pair<HWND, WPARAM>>{{window, SC_CLOSE}}));
        // Every window decides whether it closes
        QVERIFY(IsWindow(window));
    }

    void monitors()
    {
        const QScreen *primary = QGuiApplication::primaryScreen();
        QCOMPARE(win::barMonitor(QString()), win::monitorOf(primary));
        QCOMPARE(win::barMonitor(primary->name()), win::monitorOf(primary));
        QCOMPARE(win::monitorNamed(u"no such screen"_s), nullptr);
        QCOMPARE(win::barMonitor(u"no such screen"_s), nullptr);
        QCOMPARE(win::monitorNamed(QString()), nullptr);
        QCOMPARE(win::monitorOf(nullptr), nullptr);
        // There are none if no monitor is connected
        const auto displays = win::displayMonitors();
        for (auto display = displays.begin(); display != displays.end(); ++display) {
            QVERIFY(display.key().startsWith(u"\\\\.\\"_s));
            QVERIFY(!display.value().isEmpty());
        }
    }

    void aRegionHasTheShapeOfItsPath()
    {
        // A square with a size of 10 and a hole of 4, on a screen with 200% scaling
        const HRGN region = win::svgRegion(u"M0 0H10V10H0Z M3 3V7H7V3Z"_s, {5, 5}, {60, 60}, 2);
        QVERIFY(region != nullptr);
        RECT box{};
        GetRgnBox(region, &box);
        QCOMPARE(QRect(QPoint(box.left, box.top), QPoint(box.right - 1, box.bottom - 1)), QRect(10, 10, 20, 20));
        QVERIFY(PtInRegion(region, 12, 12));
        QVERIFY(!PtInRegion(region, 20, 20));
        QVERIFY(!PtInRegion(region, 40, 40));
        DeleteObject(region);
        const HRGN none = win::svgRegion(u"M0 0H10V10H0Z"_s, {}, {}, 1);
        QCOMPARE(GetRgnBox(none, &box), NULLREGION);
        DeleteObject(none);
    }
};

YASB_TEST(TestWinWindow)
#include "tst_win_window.moc"
