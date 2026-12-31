#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

#include <stop_token>

// Reads and writes ZIP files. All functions throw background::Failure.
namespace zip {

using Files = QMap<QString, QByteArray>;

// Returns the files of an archive by path, for example icons/note.svg. Throws if the archive is damaged, or if it
// contains a path that is outside of the target folder or invalid on Windows.
Files read(const QByteArray &archive);
QByteArray make(const Files &files);

struct Source
{
    // The path inside the archive
    QString name;
    QString path;
};
// Creates an archive with these files and reads it again to verify them. Throws background::Cancelled if a stop is
// requested.
void pack(const QList<Source> &sources, const QString &archive, const std::stop_token &stop = {});
// Unpacks the archive to the folder. If read() would reject the archive, nothing is written.
void unpack(const QString &archive, const QString &folder, const std::stop_token &stop = {});

} // namespace zip
