#include "icons/icon_provider.h"

#include "icons/icon_service.h"

QImage IconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const int width = requestedSize.width() > 0 ? requestedSize.width() : 16;
    QImage image;
    if (const auto source = IconSource::fromUrl(id))
        image = IconService::instance().icon(*source, width);
    if (image.isNull()) {
        // Return a transparent image, because Image logs a warning for a missing one
        image = QImage(width, width, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
    }
    if (size != nullptr)
        *size = image.size();
    return image;
}
