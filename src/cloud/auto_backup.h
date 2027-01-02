#pragma once

#include "cloud/config_files.h"
#include "cloud/outside.h"

// Automatic backups after a change of the config. autobackup.json contains the state of the last check.
namespace cloud {

// Runs one check and returns the exit code. Called by the scheduled task. A backup is only created if the config has
// changed and then stayed the same until the next check, so that not every save creates one. Turns itself off if there
// is no subscription.
int autoBackup(const Outside &outside = {});

// Marks these files as backed up, so there is no new backup until they change again
void rememberBackedUp(const QList<ConfigFile> &files);

} // namespace cloud
