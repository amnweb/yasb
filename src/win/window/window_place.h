#pragma once

#include <QString>

class QWindow;

namespace win {

// Shows the window with the position and size it had when it was closed. If its screen no longer exists, another one is
// used. name is the key used to save them.
void showInPlace(QWindow *window, const QString &name);

} // namespace win
