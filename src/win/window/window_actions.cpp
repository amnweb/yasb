#include "win/window/window_actions.h"

#include "core/background.h"

#include <QDebug>

// Exported by user32.lib, but not declared in any header
extern "C" BOOL WINAPI EndTask(HWND window, BOOL shutDown, BOOL force);

namespace {

void command(HWND window, WPARAM command, int fallback)
{
    // Apps that run as administrator don't accept messages from YASB, but this also works for them
    if (!PostMessageW(window, WM_SYSCOMMAND, command, 0))
        ShowWindowAsync(window, fallback);
}

} // namespace

HWND win::ownerWindow(HWND window)
{
    if (const HWND owner = GetAncestor(window, GA_ROOTOWNER))
        return owner;
    const HWND root = GetAncestor(window, GA_ROOT);
    return root != nullptr ? root : window;
}

HWND win::activeWindowOf(HWND owner)
{
    const HWND last = GetLastActivePopup(owner);
    return last != nullptr && IsWindowVisible(last) ? last : owner;
}

bool win::isInFront(HWND owner)
{
    const HWND front = GetForegroundWindow();
    return front != nullptr && ownerWindow(front) == owner;
}

bool win::canMinimize(HWND window)
{
    return (GetWindowLongW(window, GWL_STYLE) & WS_MINIMIZEBOX) != 0 && IsWindowEnabled(window);
}

void win::minimizeWindow(HWND window)
{
    command(window, SC_MINIMIZE, SW_MINIMIZE);
}

void win::restoreWindow(HWND window)
{
    command(window, SC_RESTORE, SW_RESTORE);
}

void win::showWindow(HWND window)
{
    ShowWindowAsync(window, SW_SHOW);
}

void win::bringToFront(HWND window)
{
    SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    SetForegroundWindow(window);
}

void win::takeFocus(HWND window)
{
    const HWND front = GetForegroundWindow();
    const DWORD other = front != nullptr ? GetWindowThreadProcessId(front, nullptr) : 0, own = GetCurrentThreadId();
    // Only the active app can pass on the focus, or an app that is attached to its input
    const bool attached = other != 0 && other != own && AttachThreadInput(own, other, TRUE);
    SetForegroundWindow(window);
    SetFocus(window);
    if (attached)
        AttachThreadInput(own, other, FALSE);
}

void win::closeWindow(HWND window)
{
    // This returns after the user has answered a prompt such as "Save changes?"
    background::start([window = ownerWindow(window)] {
        DWORD_PTR result = 0;
        if (SendMessageTimeoutW(window, WM_SYSCOMMAND, SC_CLOSE, 0, SMTO_ABORTIFHUNG, 2000, &result) != 0
            || !IsHungAppWindow(window) || PostMessageW(window, WM_CLOSE, 0, 0))
            return;
        if (!EndTask(window, FALSE, FALSE))
            qWarning().noquote() << "Could not close a window that hangs:" << errorText();
    });
}
