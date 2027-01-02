#pragma once

#include <QDateTime>
#include <QString>

#include <optional>

// A file or folder found by name
struct FoundFile
{
    // With backslashes
    QString path;
    bool isFolder = false;
    qint64 size = 0;
};

struct FileTimes
{
    QDateTime created;
    QDateTime modified;
};
// Returns nothing if the file no longer exists. For a shortcut, these are the times of the shortcut itself. QFileInfo
// would return those of its target.
std::optional<FileTimes> fileTimes(const QString &path);
