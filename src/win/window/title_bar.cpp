#include "win/window/title_bar.h"

#include "win/events/window_messages.h"
#include "win/window/dwm.h"

#include <QWindow>

#include <windowsx.h>

namespace {

int resizeBorder(HWND handle)
{
    const UINT dpi = GetDpiForWindow(handle);
    return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

int titleBarHeight(const QWindow *window)
{
    return window->property("titleBarHeight").toInt();
}

LRESULT partAt(QWindow *window, HWND handle, POINT point)
{
    ScreenToClient(handle, &point);
    const double x = point.x / window->devicePixelRatio(), y = point.y / window->devicePixelRatio();
    if (y >= titleBarHeight(window))
        return HTCLIENT;
    QString part;
    QMetaObject::invokeMethod(window, "titleBarPart", qReturnArg(part), x, y);
    return part == "maximize"_L1 ? HTMAXBUTTON : part == "caption"_L1 ? HTCAPTION : HTCLIENT;
}

void showMenu(HWND handle, POINT point)
{
    const HMENU menu = GetSystemMenu(handle, FALSE);
    const bool maximized = IsZoomed(handle);
    const auto enable = [menu](UINT command, bool on) {
        EnableMenuItem(menu, command, MF_BYCOMMAND | (on ? MF_ENABLED : MF_GRAYED));
    };
    enable(SC_RESTORE, maximized);
    for (const UINT command : {SC_MOVE, SC_SIZE, SC_MAXIMIZE})
        enable(command, !maximized);
    win::refreshMenuTheme();
    if (const int command = TrackPopupMenu(menu, TPM_RETURNCMD, point.x, point.y, 0, handle, nullptr))
        PostMessageW(handle, WM_SYSCOMMAND, WPARAM(command), 0);
}

// Windows handles the mouse above the maximize button itself because of the snap layouts, so QML has to be told the
// state of the button
void setMaximizeLook(QWindow *window, bool hovered, bool pressed)
{
    window->setProperty("maximizeHovered", hovered);
    window->setProperty("maximizePressed", pressed);
}

} // namespace

void win::extendIntoTitleBar(QWindow *window)
{
    const HWND handle = reinterpret_cast<HWND>(window->winId());
    using Handler = std::function<std::optional<LRESULT>(WPARAM, LPARAM)>;
    const auto on = [window, handle](UINT message, Handler handler) {
        onMessage(message, window, [handle, handler = std::move(handler)](HWND target, WPARAM wParam, LPARAM lParam) {
            return target == handle ? handler(wParam, lParam) : std::nullopt;
        });
    };
    on(WM_NCCALCSIZE, [handle](WPARAM wParam, LPARAM lParam) -> std::optional<LRESULT> {
        if (!wParam)
            return std::nullopt;
        // Keep the standard frame without the title bar. A maximized window extends beyond the screen by the width of
        // its border.
        RECT &area = reinterpret_cast<NCCALCSIZE_PARAMS *>(lParam)->rgrc[0];
        const LONG top = area.top;
        DefWindowProcW(handle, WM_NCCALCSIZE, wParam, lParam);
        area.top = top + (IsZoomed(handle) ? resizeBorder(handle) : 0);
        return 0;
    });
    on(WM_NCHITTEST, [window, handle](WPARAM wParam, LPARAM lParam) -> std::optional<LRESULT> {
        const LRESULT hit = DefWindowProcW(handle, WM_NCHITTEST, wParam, lParam);
        if (hit != HTCLIENT)
            return hit;
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        RECT frame;
        GetWindowRect(handle, &frame);
        if (!IsZoomed(handle) && point.y < frame.top + resizeBorder(handle))
            return HTTOP;
        return partAt(window, handle, point);
    });
    on(WM_NCRBUTTONUP, [handle](WPARAM hit, LPARAM lParam) -> std::optional<LRESULT> {
        if (hit != HTCAPTION)
            return std::nullopt;
        showMenu(handle, {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
        return 0;
    });
    on(WM_SYSCOMMAND, [window, handle](WPARAM command, LPARAM key) -> std::optional<LRESULT> {
        // Alt+Space
        if ((command & 0xFFF0) != SC_KEYMENU || key != ' ')
            return std::nullopt;
        POINT corner{0, qRound(titleBarHeight(window) * window->devicePixelRatio())};
        ClientToScreen(handle, &corner);
        showMenu(handle, corner);
        return 0;
    });
    on(WM_NCMOUSEMOVE, [window, handle](WPARAM hit, LPARAM) -> std::optional<LRESULT> {
        const bool hovered = hit == HTMAXBUTTON;
        setMaximizeLook(window, hovered, hovered && window->property("maximizePressed").toBool());
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE | TME_NONCLIENT, handle, 0};
        TrackMouseEvent(&track);
        return std::nullopt;
    });
    const auto left = [window](WPARAM, LPARAM) -> std::optional<LRESULT> {
        setMaximizeLook(window, false, false);
        return std::nullopt;
    };
    on(WM_NCMOUSELEAVE, left);
    on(WM_MOUSEMOVE, left);
    const auto pressed = [window](WPARAM hit, LPARAM) -> std::optional<LRESULT> {
        if (hit != HTMAXBUTTON)
            return std::nullopt;
        setMaximizeLook(window, true, true);
        return 0;
    };
    on(WM_NCLBUTTONDOWN, pressed);
    on(WM_NCLBUTTONDBLCLK, pressed);
    on(WM_NCLBUTTONUP, [window, handle](WPARAM hit, LPARAM) -> std::optional<LRESULT> {
        if (hit != HTMAXBUTTON)
            return std::nullopt;
        // The message can arrive twice, but only the first one finds the button pressed
        if (window->property("maximizePressed").toBool()) {
            setMaximizeLook(window, true, false);
            PostMessageW(handle, WM_SYSCOMMAND, IsZoomed(handle) ? SC_RESTORE : SC_MAXIMIZE, 0);
        }
        return 0;
    });
    // Otherwise Windows would also draw its own buttons
    SetWindowLongPtrW(handle, GWL_STYLE, GetWindowLongPtrW(handle, GWL_STYLE) & ~LONG_PTR(WS_SYSMENU));
    SetWindowPos(handle, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    allowDarkMenus(handle);
}
