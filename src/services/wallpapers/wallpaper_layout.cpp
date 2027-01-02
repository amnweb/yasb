#include "services/wallpapers/wallpaper_layout.h"

#include <QImageReader>
#include <QPainter>

namespace {

struct Placed
{
    QImage picture;
    // The position on the monitor
    QPoint position;
};

QImage scaled(const QImage &picture, const QSize &size)
{
    return size == picture.size() ? picture : picture.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

// Scales the picture to cover the area or to fit into it
QImage scaledTo(const QImage &picture, const QSize &area, bool covers)
{
    const double across = double(area.width()) / picture.width();
    const double down = double(area.height()) / picture.height();
    const double scale = covers ? std::max(across, down) : std::min(across, down);
    return scaled(picture, {int(picture.width() * scale + 0.5), int(picture.height() * scale + 0.5)});
}

QPoint anchored(const QImage &picture, const QSize &area, bool covers)
{
    return {(area.width() - picture.width()) / 2, (area.height() - picture.height()) / (covers ? 3 : 2)};
}

// Windows only shows a picture across monitors if they have the same size and are placed next to each other without
// gaps or offsets
bool makeOneScreen(const QList<QRect> &monitors, const QSize &desktop)
{
    qint64 covered = 0;
    for (const QRect &monitor : monitors) {
        if (monitor.size() != monitors.first().size())
            return false;
        covered += qint64(monitor.width()) * monitor.height();
    }
    return covered == qint64(desktop.width()) * desktop.height();
}

bool goesAcross(const QImage &picture, const QList<QRect> &monitors, const QSize &desktop,
                const WallpaperSettings &settings)
{
    return monitors.size() > 1 && picture.width() >= picture.height()
           && double(picture.width()) / picture.height() > settings.panoramaThreshold
           && makeOneScreen(monitors, desktop);
}

QImage tiled(const QImage &picture, const QSize &size)
{
    QImage tiles(size, QImage::Format_RGB32);
    QPainter painter(&tiles);
    for (int y = 0; y < size.height(); y += picture.height()) {
        for (int x = 0; x < size.width(); x += picture.width())
            painter.drawImage(x, y, picture);
    }
    return tiles;
}

Placed onMonitor(const QImage &picture, const QSize &monitor, WallpaperFit fit)
{
    if (fit == WallpaperFit::Stretch)
        return {scaled(picture, monitor), {}};
    if (fit == WallpaperFit::Center)
        return {picture, anchored(picture, monitor, false)};
    const bool covers = fit == WallpaperFit::Fill;
    const QImage fitting = scaledTo(picture, monitor, covers);
    return {fitting, anchored(fitting, monitor, covers)};
}

} // namespace

QImage wallpaper_layout::read(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    return reader.read();
}

QSize wallpaper_layout::copySize(const QSize &size, const WallpaperSettings &settings)
{
    if (!settings.limits || size.isEmpty())
        return size;
    const double aspect = double(size.width()) / size.height();
    const int monitor = settings.limits->monitor;
    const int limit = std::max(settings.limits->desktop, int(std::max(monitor * aspect, monitor / aspect)));
    if (size.width() <= limit && size.height() <= limit)
        return size;
    // Each side is rounded down separately
    return {std::clamp(int(double(limit) / size.height() * size.width()), 1, limit),
            std::clamp(int(double(limit) / size.width() * size.height()), 1, limit)};
}

QList<QImage> wallpaper_layout::onMonitors(const QImage &picture, const QList<QRect> &monitors,
                                           const WallpaperSettings &settings)
{
    const QImage copy = scaled(picture, copySize(picture.size(), settings));
    QRect bounds;
    for (const QRect &monitor : monitors)
        bounds |= monitor;
    const QSize desktop(bounds.x() + bounds.width(), bounds.y() + bounds.height());

    // A single picture for the whole desktop. Every monitor shows a part of it.
    std::optional<Placed> whole;
    const bool canGoAcross = settings.fit == WallpaperFit::Fit || settings.fit == WallpaperFit::Fill;
    if (settings.fit == WallpaperFit::Tile) {
        whole = Placed{tiled(copy, desktop), {}};
    } else if (settings.fit == WallpaperFit::Span
               || (canGoAcross && goesAcross(copy, monitors, bounds.size(), settings))) {
        const bool covers = settings.fit != WallpaperFit::Fit;
        const QImage across = scaledTo(copy, desktop, covers);
        whole = Placed{across, anchored(across, desktop, covers)};
    }

    QList<QImage> images;
    for (const QRect &monitor : monitors) {
        const Placed placed = whole ? Placed{whole->picture, whole->position - monitor.topLeft()}
                                    : onMonitor(copy, monitor.size(), settings.fit);
        QImage image(monitor.size(), QImage::Format_RGB32);
        image.fill(settings.background);
        QPainter(&image).drawImage(placed.position, placed.picture);
        images.append(image);
    }
    return images;
}
