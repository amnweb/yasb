#include "services/wallpapers/wallpaper_changer.h"

#include <QCoreApplication>

WallpaperChanger &WallpaperChanger::instance()
{
    static WallpaperChanger *const changer = [] {
        auto *made = new WallpaperChanger([](const auto &request) { return new WallpaperTransition(request); });
        connect(qApp, &QCoreApplication::aboutToQuit, made, &WallpaperChanger::stop);
        return made;
    }();
    return *changer;
}

WallpaperChanger::WallpaperChanger(MakeTransition makeTransition)
    : m_makeTransition(std::move(makeTransition))
{
}

WallpaperChanger::~WallpaperChanger()
{
    stop();
}

bool WallpaperChanger::set(const QString &path, const QString &monitor, const QString &effect, int duration,
                           std::function<void()> done)
{
    if (isPlaying())
        return false;
    // Remove a finished transition that is still on the desktop
    stop();
    if (effect.isEmpty() || duration <= 0) {
        if (!DesktopWallpaper::instance().set(monitor, path))
            return false;
        done();
        return true;
    }

    TransitionRequest request = requestFor(path, monitor);
    request.effect = effect;
    request.duration = duration;
    WallpaperTransition *transition = m_transition = m_makeTransition(request);
    connect(transition, &WallpaperTransition::closed, this, [this] { m_transition = nullptr; });
    connect(transition, &WallpaperTransition::finished, this, [transition, path, monitor, done] {
        if (DesktopWallpaper::instance().set(monitor, path))
            done();
        else
            // The wallpaper hasn't changed, so Windows doesn't destroy the window of the transition. Close it here.
            transition->close();
    });
    transition->start();
    return true;
}

void WallpaperChanger::stop()
{
    if (m_transition != nullptr)
        m_transition->close();
}

TransitionRequest WallpaperChanger::requestFor(const QString &path, const QString &monitor) const
{
    DesktopWallpaper &desktop = DesktopWallpaper::instance();
    TransitionRequest request{.path = path, .shown = desktop.shown(monitor)};
    if (!monitor.isEmpty() || request.shown.isEmpty()) {
        for (const auto &[id, area] : desktop.monitors()) {
            if (id == monitor)
                request.monitor = area;
            else if (monitor.isEmpty())
                request.shownOnEach.append({area, desktop.shown(id)});
        }
    }
    return request;
}
