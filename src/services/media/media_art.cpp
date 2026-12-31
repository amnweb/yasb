#include "services/media/media_art.h"

#include <mutex>

namespace {

// QML can request images on other threads
std::mutex mutex;
QHash<int, QByteArray> kept;

} // namespace

void MediaArt::keep(const QHash<int, QByteArray> &art)
{
    const std::lock_guard lock(mutex);
    kept = art;
}

QString MediaArt::url(int number)
{
    return number != 0 ? u"image://media-art/%1"_s.arg(number) : QString();
}

QImage MediaArt::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    QByteArray file;
    {
        const std::lock_guard lock(mutex);
        file = kept.value(id.toInt());
    }
    const QImage image = QImage::fromData(file);
    if (size != nullptr)
        *size = image.size();
    const int width = requestedSize.width(), height = requestedSize.height();
    if (image.isNull() || (width <= 0 && height <= 0))
        return image;
    return image.scaled(width > 0 ? width : image.width(), height > 0 ? height : image.height(), Qt::KeepAspectRatio,
                        Qt::SmoothTransformation);
}
