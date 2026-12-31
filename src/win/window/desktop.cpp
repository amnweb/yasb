#include "win/window/desktop.h"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>

#include <dwmapi.h>

QString win::windowTitle(HWND window)
{
    std::wstring text(size_t(GetWindowTextLengthW(window)) + 1, L'\0');
    text.resize(size_t(GetWindowTextW(window, text.data(), int(text.size()))));
    return QString::fromStdWString(text);
}

QString win::className(HWND window)
{
    wchar_t name[257];
    return QString::fromWCharArray(name, GetClassNameW(window, name, ARRAYSIZE(name)));
}

DWORD win::processId(HWND window)
{
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process;
}

bool win::isCloaked(HWND window)
{
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked != 0;
}

QList<HWND> win::topLevelWindows()
{
    QList<HWND> windows;
    EnumWindows(
        [](HWND window, LPARAM list) -> BOOL {
            reinterpret_cast<QList<HWND> *>(list)->append(window);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&windows));
    return windows;
}

bool win::isShellWindow(HWND window)
{
    static const QStringList classes = {
        u"Progman"_s,        u"WorkerW"_s,   u"XamlWindow"_s,
        u"Shell_TrayWnd"_s,  u"CEFCLIENT"_s, u"XamlExplorerHostIslandWindow"_s,
        u"CEF-OSC-WIDGET"_s,
    };
    return classes.contains(className(window));
}

HMONITOR win::monitorOf(const QScreen *screen)
{
    const auto *native = screen ? screen->nativeInterface<QNativeInterface::QWindowsScreen>() : nullptr;
    if (native != nullptr || screen == nullptr)
        return native != nullptr ? native->handle() : nullptr;
    // There is no real screen in the tests
    return MonitorFromPoint({screen->geometry().x(), screen->geometry().y()}, MONITOR_DEFAULTTONEAREST);
}

HMONITOR win::monitorNamed(const QString &screen)
{
    const auto screens = QGuiApplication::screens();
    const auto found = std::ranges::find(screens, screen, &QScreen::name);
    return !screen.isEmpty() && found != screens.end() ? monitorOf(*found) : nullptr;
}

HMONITOR win::barMonitor(const QString &screen)
{
    const QScreen *primary = QGuiApplication::primaryScreen();
    if (!screen.isEmpty())
        return monitorNamed(screen);
    return primary != nullptr ? monitorOf(primary) : nullptr;
}

QScreen *win::targetScreen(const QString &target)
{
    QScreen *found = nullptr;
    if (target == u"cursor"_s) {
        found = QGuiApplication::screenAt(QCursor::pos());
    } else if (target == u"active"_s) {
        const HWND window = GetForegroundWindow();
        const HMONITOR monitor = window ? MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) : nullptr;
        const auto screens = QGuiApplication::screens();
        const auto on = std::ranges::find_if(screens, [&](QScreen *screen) { return monitorOf(screen) == monitor; });
        found = monitor && on != screens.end() ? *on : nullptr;
    }
    return found != nullptr ? found : QGuiApplication::primaryScreen();
}

QMap<QString, QString> win::displayMonitors()
{
    QMap<QString, QString> monitors;
    DISPLAY_DEVICEW adapter{.cb = sizeof adapter};
    for (DWORD index = 0; EnumDisplayDevicesW(nullptr, index, &adapter, 0); ++index) {
        if (!(adapter.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP))
            continue;
        DISPLAY_DEVICEW monitor{.cb = sizeof monitor};
        for (DWORD child = 0; EnumDisplayDevicesW(adapter.DeviceName, child, &monitor, EDD_GET_DEVICE_INTERFACE_NAME);
             ++child) {
            if (monitor.StateFlags & DISPLAY_DEVICE_ACTIVE && monitor.DeviceID[0]) {
                monitors.insert(QString::fromWCharArray(adapter.DeviceName), QString::fromWCharArray(monitor.DeviceID));
                break;
            }
        }
    }
    return monitors;
}
