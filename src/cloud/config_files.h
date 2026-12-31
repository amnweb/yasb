#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Finds the files of the user's config that are backed up
namespace cloud {

struct ConfigFile
{
    // The path relative to the config folder, with / as separator
    QString name;
    QString path;
    qint64 size = 0;
    // In nanoseconds since 1970
    qint64 changed = 0;
};

// Returns the files sorted by name. Logs, temporary files, links and files that match a rule in exclude are left out. A
// rule with a / is compared with the whole path, any other rule with the file name in every folder. * matches any text,
// ? one character and [ab] one of these characters. config.yaml is always included. Throws background::Failure if there
// is no config folder.
QList<ConfigFile> configFiles(const QStringList &rules);

qint64 sizeOf(const QList<ConfigFile> &files);

} // namespace cloud
