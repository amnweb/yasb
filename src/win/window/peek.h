#pragma once

#include "win/windows.h"

// Aero Peek hides all other windows to show a single one, like the Windows taskbar does
namespace win {

// Whether Peek is available. It is undocumented, so it may be missing in some versions of Windows.
bool canPeek();
// Only shows window, and places it below the window under. If window is null, Peek ends.
void peek(HWND window, HWND under);
// Keeps a window of YASB visible during Peek
void keepInPeek(HWND window);

} // namespace win
