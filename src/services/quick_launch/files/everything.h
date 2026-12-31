#pragma once

#include "services/quick_launch/files/found_file.h"

#include <QList>

// Everything by voidtools indexes the names of all files. This uses the DLL from its SDK:
// https://www.voidtools.com/support/everything/sdk/
namespace everything {

bool isRunning();
// Returns nothing if Everything isn't running
QList<FoundFile> search(const QString &query, int most);
// The path of the program, or an empty string if it isn't installed
QString program();

} // namespace everything
