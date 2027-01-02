#pragma once

// Lets Windows save crash dumps of yasb.exe. By default, Windows only logs crashes in the Event Viewer and doesn't save
// a dump that could be debugged. Both functions need administrator rights and print what they did.
// https://learn.microsoft.com/en-us/windows/win32/wer/collecting-user-mode-dumps
namespace crashdumps {
bool enable();
bool disable();
} // namespace crashdumps
