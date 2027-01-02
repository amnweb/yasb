#pragma once

#include "services/wallpapers/desktop_wallpaper.h"

#include <QImage>
#include <QObject>

#include <memory>

// The parameters of a transition
struct TransitionRequest
{
    QString path;
    // A name from transition_effects::names()
    QString effect;
    // In milliseconds
    int duration = 0;
    // The monitor that gets the wallpaper. Null for all monitors.
    QRect monitor;
    // The current wallpaper of the monitor or of all monitors. Empty if the monitors have different ones.
    QString shown;
    // The current wallpaper of every monitor if they are different
    QList<std::pair<QRect, QString>> shownOnEach;
};

// The images for a transition and the areas of the monitors
struct TransitionPlan
{
    // Relative to the top left corner of the desktop. Empty if there is no transition.
    QList<QRect> areas;
    QString path;
    // The old wallpaper: one file for all areas, or one for each area
    QStringList shown;

    // Uses the monitors that are currently connected
    static TransitionPlan make(const TransitionRequest &request, const QList<QRect> &monitors, WallpaperFit fit);

    // The old and new wallpaper for each area. Empty if one of them can't be read.
    struct Images
    {
        QList<QImage> before;
        QList<QImage> after;
    };
    Images load(const WallpaperSettings &settings) const;
};

// Plays a short animation in a window between the wallpaper and the desktop icons. When it has finished, the caller
// sets the wallpaper, and Windows destroys the window when it shows the new one. The object deletes itself after closed
// was emitted.
class WallpaperTransition : public QObject
{
    Q_OBJECT

public:
    explicit WallpaperTransition(const TransitionRequest &request);
    ~WallpaperTransition() override;

    virtual void start();
    // Removes the window from the desktop
    virtual void close();
    // True until the wallpaper can be set
    bool isPlaying() const { return m_playing; }

Q_SIGNALS:
    // The wallpaper can be set now. Also emitted if there was nothing to play.
    void finished();
    void closed();

protected:
    void finish();

private:
    struct Native;

    void show(const TransitionPlan &plan, const TransitionPlan::Images &images);
    void windowDestroyed();

    const TransitionRequest m_request;
    std::unique_ptr<Native> m_native;
    bool m_playing = true;
    bool m_closed = false;
};
