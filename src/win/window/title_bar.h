#pragma once

class QWindow;

namespace win {

// Lets the window draw its own title bar and keeps the frame, snapping, snap layouts and window menu of Windows. The
// window must be a TitleBarWindow in QML, which provides the positions of the items in its title bar.
void extendIntoTitleBar(QWindow *window);

} // namespace win
