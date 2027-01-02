#include "services/wallpapers/wallpaper_library.h"

#include "core/background.h"
#include "core/paths.h"
#include "services/wallpapers/thumbnail_cache.h"
#include "services/wallpapers/wallpaper_changer.h"
#include "services/wallpapers/wallpaper_files.h"
#include "win/window/desktop.h"

#include <QFileInfo>
#include <QGuiApplication>
#include <QPointer>
#include <QRandomGenerator>
#include <QScreen>
#include <QStandardPaths>

struct WallpaperLibrary::Found
{
    QStringList files;
    QHash<QString, int> current;
};

namespace {

// A single worker, so that scans finish in the order they were started
background::Worker &scanner()
{
    static auto *const worker = new background::Worker;
    return *worker;
}

// The area of every screen in pixels, by its name
QHash<QString, QRect> screenAreas()
{
    QHash<QString, QRect> areas;
    for (const QScreen *screen : QGuiApplication::screens()) {
        MONITORINFO info{.cbSize = sizeof info};
        if (GetMonitorInfoW(win::monitorOf(screen), &info))
            areas[screen->name()] = QRect(info.rcMonitor.left, info.rcMonitor.top,
                                          info.rcMonitor.right - info.rcMonitor.left,
                                          info.rcMonitor.bottom - info.rcMonitor.top);
    }
    return areas;
}

QHash<QString, int> currentIn(const QStringList &files, const QHash<QString, QRect> &screens)
{
    DesktopWallpaper &desktop = DesktopWallpaper::instance();
    QHash<QString, QString> shown;
    for (const auto &[id, area] : desktop.monitors()) {
        for (const auto &[screen, screenArea] : screens.asKeyValueRange()) {
            if (screenArea == area)
                shown[screen] = paths::key(desktop.shown(id));
        }
    }
    QHash<QString, int> current;
    for (int index = 0; index < files.size() && current.size() < shown.size(); ++index) {
        const QString file = paths::key(files[index]);
        for (const auto &[screen, wallpaper] : std::as_const(shown).asKeyValueRange()) {
            if (wallpaper == file)
                current[screen] = index;
        }
    }
    return current;
}

QString lastRandom;

} // namespace

WallpaperLibrary::WallpaperLibrary(QObject *parent)
    : WallpaperLibrary(&WallpaperChanger::instance(), parent)
{
}

WallpaperLibrary::WallpaperLibrary(WallpaperChanger *changer, QObject *parent)
    : QObject(parent)
    , m_changer(changer)
{
}

void WallpaperLibrary::refresh()
{
    const QStringList folders = !m_folders.isEmpty()
                                    ? m_folders
                                    : QStringList{QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)};
    if (++m_scans == 1)
        emit scanningChanged();
    scanner().submit([self = QPointer(this), folders, screens = screenAreas()] {
        Found found{wallpaper_files::in(folders), {}};
        if (!found.files.isEmpty())
            found.current = currentIn(found.files, screens);
        background::post([self, found] {
            if (self)
                self->scanned(found);
        });
        thumbnail_cache::prune();
    });
}

void WallpaperLibrary::scanned(const Found &found)
{
    --m_scans;
    QVariantList images;
    for (const QString &file : found.files)
        images.append(QVariantMap{{u"path"_s, file}, {u"name"_s, QFileInfo(file).completeBaseName()}});
    if (images != m_images) {
        m_images = images;
        m_current = found.current;
        emit imagesChanged();
    } else if (found.current != m_current && !m_changer->isPlaying()) {
        // During a transition Windows still returns the old wallpaper, so wait until it has finished
        m_current = found.current;
        emit currentChanged();
    }
    if (!scanning())
        emit scanningChanged();
    if (std::exchange(m_wantsRandom, false))
        setRandom();
}

int WallpaperLibrary::currentIndex(const QString &screenName)
{
    return m_current.value(screenName, -1);
}

int WallpaperLibrary::screenCount()
{
    return int(DesktopWallpaper::instance().monitors().size());
}

bool WallpaperLibrary::setWallpaper(const QString &path)
{
    if (!set(path, {}))
        return false;
    const auto image = std::ranges::find_if(
        m_images, [&path](const QVariant &image) { return image.toMap()[u"path"_s].toString() == path; });
    if (image != m_images.end()) {
        m_current.clear();
        for (const QScreen *screen : QGuiApplication::screens())
            m_current[screen->name()] = int(image - m_images.begin());
        emit currentChanged();
    }
    return true;
}

bool WallpaperLibrary::setWallpaperOn(const QString &path, int screen)
{
    const QString monitor = DesktopWallpaper::instance().monitors().value(screen).id;
    return !monitor.isEmpty() && set(path, monitor);
}

void WallpaperLibrary::setRandomWallpaper()
{
    m_wantsRandom = true;
    refresh();
}

bool WallpaperLibrary::set(const QString &path, const QString &monitor)
{
    return m_changer->set(path, monitor, m_transition, m_transitionDuration, [self = QPointer(this), path] {
        if (self)
            emit self->wallpaperSet(path);
    });
}

void WallpaperLibrary::setRandom()
{
    QStringList choices;
    for (const QVariant &image : std::as_const(m_images))
        choices.append(image.toMap()[u"path"_s].toString());
    if (choices.size() > 1)
        choices.removeOne(lastRandom);
    if (choices.isEmpty())
        return;
    const QString pick = choices[QRandomGenerator::global()->bounded(choices.size())];
    if (setWallpaper(pick))
        lastRandom = pick;
}
