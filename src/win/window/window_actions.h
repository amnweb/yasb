#pragma once

#include "win/windows.h"

// Actions for windows of other apps. None of these functions wait for the app.
namespace win {

// Returns the owner of the window, for example the main window of a dialog. If it has none, the window itself is
// returned.
HWND ownerWindow(HWND window);
// Returns the last active dialog or popup of the owner, or the owner itself
HWND activeWindowOf(HWND owner);
// Whether the owner or one of its dialogs has the focus
bool isInFront(HWND owner);
bool canMinimize(HWND window);

void minimizeWindow(HWND window);
void restoreWindow(HWND window);
void showWindow(HWND window);
void bringToFront(HWND window);
// Activates a window of YASB, even if another app has the focus
void takeFocus(HWND window);
// Closes the window like its close button. If the app hangs, it is ended.
void closeWindow(HWND window);

} // namespace win
