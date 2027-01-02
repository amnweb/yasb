#pragma once

#include "app/bar_process.h"
#include "cloud/api.h"

#include <functional>

// Backup, restore and saving a copy, for the window, yasbc and the scheduled task. They throw background::Failure, or
// background::Cancelled if a stop is requested. In both cases nothing has been changed.
namespace cloud {

// The maximum length the server accepts
inline constexpr int LONGEST_NOTE = 100;

// Called with the current step, for example "Uploading..."
using Status = std::function<void(const QString &)>;

struct Restored
{
    int files = 0;
    // False if YASB was running before and could not be started again
    bool barRuns = true;
};

// The name of this PC
QString deviceName();

// Encrypts and uploads the config. Returns the ID of the new backup. The default note is the name of the PC.
QString backUp(Api &api, const QString &note, qint64 mostBytes, const Status &status);
// Replaces everything in the config folder except .git. The old files are saved in the safety folder, which keeps the
// last five copies.
Restored restore(Api &api, const QString &id, const BarProcess &bar, const Status &status);
// Saves the files in a new folder inside the given one, and returns its path
QString saveCopy(Api &api, const Backup &backup, const QString &folder, const Status &status);

} // namespace cloud
