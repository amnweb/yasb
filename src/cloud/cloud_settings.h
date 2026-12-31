#pragma once

#include <QStringList>

namespace cloud {

inline constexpr int MOST_RULES = 100;

// The settings of the Cloud window in settings.json. The scheduled task and yasbc use them as well.
struct Settings
{
    // Patterns for files that are not backed up, see configFiles()
    QStringList exclude;
    bool autoBackup = false;
    bool detailedLog = false;

    static Settings load();
    // Returns false if the file can't be written
    bool save() const;
};

// Starts logging to a file in dataPath(). Without a detailed log, only warnings and errors are written.
void startLog(const QString &file, bool alsoToConsole);
void setDetailedLog(bool on);

} // namespace cloud
