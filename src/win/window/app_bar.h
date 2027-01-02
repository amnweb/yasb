#pragma once

#include "win/windows.h"

#include <QString>

#include <optional>
#include <shellapi.h>

class QScreen;

namespace win {

// The message the shell sends to the bar about fullscreen apps and changes of the reserved space, with an ABN_ code
constexpr UINT WM_APPBAR = WM_USER + 100;

// Registers a window as an app bar. It is notified about fullscreen apps and can reserve space at the edge of the
// screen.
class AppBar
{
public:
    void add(HWND window, Qt::Edge edge, int thickness, const QScreen *screen, bool reserveSpace, bool alwaysOnTop);
    void remove();
    // Requests the space again if another app bar had used a part of it. Returns whether it was requested.
    bool reclaim();
    bool isAdded() const { return m_data.has_value(); }

private:
    std::optional<APPBARDATA> m_data;
    // The last requested area. Empty if the bar doesn't reserve space.
    std::optional<RECT> m_wanted;
};

} // namespace win
