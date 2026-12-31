#pragma once

#include <QImage>
#include <QString>

// A cache of wallpaper thumbnails on the disk. Can be used on any thread.
namespace thumbnail_cache {

// Returns the file of a thumbnail with this size, or an empty string if it doesn't exist
QString find(const QString &picture, const QSize &size);
// Same as find(), but creates the thumbnail if it doesn't exist. Returns an empty string if the picture can't be read.
QString make(const QString &picture, const QSize &size);
// Deletes thumbnails that are older than a month, and then the oldest ones until the cache is smaller than 100 MB
void prune();

} // namespace thumbnail_cache
