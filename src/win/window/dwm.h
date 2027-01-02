#pragma once

#include "win/windows.h"

namespace win {

// Shows Mica behind the whole window. If it returns false, the window needs its own background.
bool enableMica(HWND window);

// Lets native menus of the window use the dark mode of Windows. This uses undocumented functions. If they don't exist,
// the menus stay light.
void allowDarkMenus(HWND window);
// Updates the menus if the dark mode has changed since the last menu was shown
void refreshMenuTheme();

} // namespace win
