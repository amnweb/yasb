#pragma once

#include "win/windows.h"

#include <QString>

// Communication with the running YASB, used by the other programs
namespace commands {

// Opens a pipe of CommandServer. Returns INVALID_HANDLE_VALUE if YASB isn't running.
HANDLE openPipe(const char *name, DWORD access);

// Sends a command to YASB. Returns the error, or an empty string on success.
QString send(const QString &command);

// The path of the yasb.exe in the same folder as this program
QString yasbProgram();
bool startYasb();

} // namespace commands
