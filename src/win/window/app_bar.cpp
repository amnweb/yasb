#include "win/window/app_bar.h"

#include <QScreen>

void win::AppBar::add(HWND window, UINT edge, int thickness, const QScreen *screen, bool reserveSpace, bool alwaysOnTop)
{
    m_wanted.reset();
    APPBARDATA &data = m_data.emplace(APPBARDATA{});
    data.cbSize = sizeof data;
    data.hWnd = window;
    data.uEdge = edge;
    data.uCallbackMessage = WM_APPBAR;
    SHAppBarMessage(ABM_NEW, &data);

    LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE) | WS_EX_NOACTIVATE;
    if (alwaysOnTop)
        style |= WS_EX_TOPMOST;
    SetWindowLongPtrW(window, GWL_EXSTYLE, style);

    // In Qt, the position of a screen is in physical pixels, but its size is scaled
    const QRect area = screen->geometry();
    const qreal ratio = screen->devicePixelRatio();
    const int size = int(thickness * ratio);
    data.rc = {area.x(), area.y(), area.x() + int(area.width() * ratio), area.y() + int(area.height() * ratio)};
    switch (edge) {
    case ABE_TOP:
        data.rc.bottom = data.rc.top + size;
        break;
    case ABE_BOTTOM:
        data.rc.top = data.rc.bottom - size;
        break;
    case ABE_LEFT:
        data.rc.right = data.rc.left + size;
        break;
    default:
        data.rc.left = data.rc.right - size;
    }
    if (reserveSpace) {
        m_wanted = data.rc;
        // The shell writes the reserved area to rc. It is smaller if other app bars use the same edge.
        SHAppBarMessage(ABM_SETPOS, &data);
    }
}

void win::AppBar::remove()
{
    m_wanted.reset();
    if (m_data)
        SHAppBarMessage(ABM_REMOVE, &*m_data);
    m_data.reset();
}

bool win::AppBar::reclaim()
{
    if (!m_data || !m_wanted || EqualRect(&m_data->rc, &*m_wanted))
        return false;
    m_data->rc = *m_wanted;
    SHAppBarMessage(ABM_SETPOS, &*m_data);
    return true;
}
