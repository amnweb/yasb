#include "services/wallpapers/thumbnail_cache.h"

#include "core/paths.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QImageReader>
#include <QThread>

namespace {

constexpr qint64 MAX_BYTES = 100 * 1024 * 1024;
constexpr int MAX_DAYS = 30;
// Increase this when thumbnails are generated in a different way
constexpr int VERSION = 2;

QString folder()
{
    return paths::appData(u"services/wallpapers/thumbnails"_s);
}

// The name changes when the picture was modified. Returns nothing if the picture doesn't exist.
QString fileOf(const QString &picture, const QSize &size)
{
    const QFileInfo info(picture);
    if (!info.isFile())
        return {};
    const QString identity = u"%1|%2|%3|%4|%5x%6"_s.arg(VERSION)
                                 .arg(paths::key(picture))
                                 .arg(info.lastModified().toMSecsSinceEpoch())
                                 .arg(info.size())
                                 .arg(size.width())
                                 .arg(size.height());
    const QByteArray hash = QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Blake2b_160).toHex();
    return folder() + u'/' + QString::fromLatin1(hash) + u".png"_s;
}

// Scales the picture to cover the size and crops the rest
QImage draw(const QString &picture, const QSize &size)
{
    QImageReader reader(picture);
    reader.setAutoTransform(true);
    // The reader returns the size before the picture is rotated
    const bool isTurned = reader.transformation() & QImageIOHandler::TransformationRotate90;
    const auto turned = [isTurned](const QSize &size) { return isTurned ? size.transposed() : size; };
    const QSize original = turned(reader.size());
    if (original.isValid())
        reader.setScaledSize(turned(original.scaled(size, Qt::KeepAspectRatioByExpanding)));
    QImage image = reader.read();
    if (image.isNull())
        return image;
    if (image.width() < size.width() || image.height() < size.height() || !original.isValid())
        image = image.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    return image.copy((image.width() - size.width()) / 2, (image.height() - size.height()) / 2, size.width(),
                      size.height());
}

} // namespace

QString thumbnail_cache::find(const QString &picture, const QSize &size)
{
    const QString file = fileOf(picture, size);
    return !file.isEmpty() && QFileInfo::exists(file) ? file : QString();
}

QString thumbnail_cache::make(const QString &picture, const QSize &size)
{
    const QString file = fileOf(picture, size);
    if (file.isEmpty() || QFileInfo::exists(file))
        return file;
    const QImage image = draw(picture, size);
    if (image.isNull() || !QDir().mkpath(folder()))
        return {};
    const QString unfinished = u"%1.%2.tmp"_s.arg(file).arg(quintptr(QThread::currentThreadId()));
    // This fails if another thread was faster. Keep its file, because QML may already be loading it.
    if (!image.save(unfinished, "PNG") || !QFile::rename(unfinished, file))
        QFile::remove(unfinished);
    return QFileInfo::exists(file) ? file : QString();
}

void thumbnail_cache::prune()
{
    // Sorted from oldest to newest
    const QFileInfoList files = QDir(folder()).entryInfoList(QDir::Files, QDir::Time | QDir::Reversed);
    qint64 total = 0;
    for (const QFileInfo &file : files)
        total += file.size();
    const QDateTime expired = QDateTime::currentDateTime().addDays(-MAX_DAYS);
    for (const QFileInfo &file : files) {
        if (file.lastModified() >= expired && total <= MAX_BYTES)
            break;
        if (QFile::remove(file.filePath()))
            total -= file.size();
    }
}
