#include "services/wallpapers/wallpaper_thumbnail.h"

#include "core/background.h"
#include "services/wallpapers/thumbnail_cache.h"

#include <QPointer>
#include <QThreadPool>

namespace {

// Loading a large picture uses a full CPU core for a while, so limit the number of threads
QThreadPool &workers()
{
    static QThreadPool *const pool = [] {
        auto *made = new QThreadPool;
        made->setMaxThreadCount(2);
        return made;
    }();
    return *pool;
}

} // namespace

WallpaperThumbnail::WallpaperThumbnail(QObject *parent)
    : QObject(parent)
{
    m_update.setSingleShot(true);
    m_update.setInterval(0);
    connect(&m_update, &QTimer::timeout, this, &WallpaperThumbnail::update);
    connect(this, &WallpaperThumbnail::pathChanged, &m_update, qOverload<>(&QTimer::start));
    connect(this, &WallpaperThumbnail::sizeChanged, &m_update, qOverload<>(&QTimer::start));
}

void WallpaperThumbnail::update()
{
    if (m_path.isEmpty() || m_size.isEmpty()) {
        show({});
        return;
    }
    const QString known = thumbnail_cache::find(m_path, m_size);
    show(known);
    if (!known.isEmpty())
        return;
    workers().start([self = QPointer(this), path = m_path, size = m_size] {
        const QString file = thumbnail_cache::make(path, size);
        background::post([self, path, size, file] {
            if (self && self->m_path == path && self->m_size == size)
                self->show(file);
        });
    });
}

void WallpaperThumbnail::show(const QString &file)
{
    const QUrl source = file.isEmpty() ? QUrl() : QUrl::fromLocalFile(file);
    if (source == m_source)
        return;
    m_source = source;
    emit sourceChanged();
}
