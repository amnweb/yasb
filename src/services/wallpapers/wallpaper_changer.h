#pragma once

#include "services/wallpapers/wallpaper_transition.h"

#include <functional>

// Sets the wallpaper, optionally with a transition. Only one transition can play at a time, even if it was started on
// another bar.
class WallpaperChanger : public QObject
{
    Q_OBJECT

public:
    using MakeTransition = std::function<WallpaperTransition *(const TransitionRequest &)>;

    static WallpaperChanger &instance();
    // For tests, which use their own transitions
    explicit WallpaperChanger(MakeTransition makeTransition);
    ~WallpaperChanger() override;

    // Sets the wallpaper of a monitor, or of all monitors if the ID is empty. If effect is empty or duration is 0,
    // there is no transition. done is called when the wallpaper has been set. Returns false if the wallpaper can't be
    // set, for example during a transition.
    bool set(const QString &path, const QString &monitor, const QString &effect, int duration,
             std::function<void()> done);
    bool isPlaying() const { return m_transition != nullptr && m_transition->isPlaying(); }
    // Removes a transition from the desktop when YASB exits
    void stop();

private:
    TransitionRequest requestFor(const QString &path, const QString &monitor) const;

    MakeTransition m_makeTransition;
    // Set until the window of the transition is closed
    WallpaperTransition *m_transition = nullptr;
};
