#include "services/systray/tray_monitor.h"

#include "win/events/native_window.h"
#include "win/system/process.h"

#include <shellapi.h>

namespace {

// How often the window is moved above the taskbar of Explorer
constexpr UINT RAISE_INTERVAL = 100;

// The request sent by Shell_NotifyIconGetRect
struct IconPlaceRequest
{
    DWORD signature;
    DWORD message;
    DWORD callbackSize;
    DWORD padding;
    DWORD window;
    DWORD number;
    GUID guid;
};

void raise(HWND window)
{
    SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

HWND findTray(HWND own)
{
    for (HWND window = nullptr; (window = FindWindowExW(nullptr, window, L"Shell_TrayWnd", nullptr));) {
        if (window != own
            && win::processPath(win::windowProcess(window)).endsWith(u"\\explorer.exe"_s, Qt::CaseInsensitive))
            return window;
    }
    return nullptr;
}

} // namespace

void TrayMonitor::run()
{
    // Create it as topmost, because Windows ignores this for a hidden window later
    win::NativeWindow window(
        L"Shell_TrayWnd",
        [this](UINT message, WPARAM wParam, LPARAM lParam) { return handle(m_window, message, wParam, lParam); },
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST);
    m_window = window.handle();
    if (m_window == nullptr)
        return;
    SetTimer(m_window, 1, RAISE_INTERVAL, nullptr);
    emit ready();
    // Qt's event loop also dispatches the messages of the window
    exec();
}

std::optional<LRESULT> TrayMonitor::handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    static const UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (window == nullptr)
        return std::nullopt;
    if (message == WM_CLOSE)
        return 0;
    if (message == WM_TIMER) {
        raise(window);
        return 0;
    }
    if (message == taskbarCreated) {
        // ITaskbarList uses this property to find the window with the taskbar buttons
        SetPropW(window, L"TaskbandHWND", window);
        return 0;
    }
    if (message == WM_COPYDATA) {
        const auto *sent = reinterpret_cast<const COPYDATASTRUCT *>(lParam);
        if (sent->cbData == 0 || sent->lpData == nullptr)
            return 0;
        if (sent->dwData == 1) {
            if (const auto read = TrayMessage::read({static_cast<const char *>(sent->lpData), qsizetype(sent->cbData)}))
                emit received(*read);
        } else if (sent->dwData == 3 && sent->cbData >= sizeof(IconPlaceRequest)) {
            // Apps request the position of their icon to open a window next to it. The user has just clicked the icon,
            // so return the position of the cursor.
            POINT cursor{};
            GetCursorPos(&cursor);
            const DWORD corner = static_cast<const IconPlaceRequest *>(sent->lpData)->message;
            if (corner == 1)
                return LONG(MAKELONG(cursor.x, cursor.y + 1));
            return corner == 2 ? LRESULT(LONG(MAKELONG(cursor.x + 1, cursor.y - 1))) : 0;
        }
    }
    if (message == WM_COPYDATA || message == WM_ACTIVATEAPP || message == WM_COMMAND || message >= WM_USER)
        return passOn(window, message, wParam, lParam);
    return std::nullopt;
}

std::optional<LRESULT> TrayMonitor::passOn(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (!IsWindow(m_tray))
        m_tray = findTray(window);
    if (m_tray == nullptr)
        return std::nullopt;
    // An undocumented message whose result isn't used
    if (message == WM_USER + 372) {
        PostMessageW(m_tray, message, wParam, lParam);
        return std::nullopt;
    }
    return SendMessageW(m_tray, message, wParam, lParam);
}
