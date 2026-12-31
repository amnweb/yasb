#pragma once

#include "services/media/media_player.h"

#include <QList>
#include <QObject>

#include <memory>

// All apps that report media playback to Windows, identified by their app ID. Tests use their own implementation.
class MediaSessions : public QObject
{
    Q_OBJECT

public:
    enum Command { PlayPause, Previous, Next };

    static std::unique_ptr<MediaSessions> ofWindows();

    virtual void send(const QString &id, Command command) = 0;
    virtual void setShuffle(const QString &id, bool shuffle) = 0;
    // none, track or list
    virtual void setRepeat(const QString &id, const QString &repeat) = 0;
    // Emits sought when the player has accepted the new position
    virtual void seek(const QString &id, double seconds) = 0;

Q_SIGNALS:
    // All apps and the current one. follow is true if Windows has switched to another app.
    void appsChanged(const QList<MediaApp> &apps, const QString &current, bool follow);
    void playbackChanged(const QString &id, const MediaPlayback &playback);
    void timelineChanged(const QString &id, const MediaTimeline &timeline);
    void trackChanged(const QString &id, const MediaTrack &track);
    void sought(const QString &id, double seconds);
};
