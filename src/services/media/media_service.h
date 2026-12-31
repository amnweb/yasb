#pragma once

#include "services/media/media_sessions.h"

#include <QHash>

#include <optional>

// All media players and the current one, shared by all widgets
class MediaService : public QObject
{
    Q_OBJECT

public:
    // Returns the existing instance, or creates one that uses the media sessions of Windows
    static MediaService *instance();

    explicit MediaService(std::unique_ptr<MediaSessions> sessions, QObject *parent = nullptr);
    ~MediaService() override;

    int count() const { return int(m_players.size()); }
    // The current player of Windows, or the one selected with switchPlayer()
    std::optional<MediaPlayer> player() const;

    void send(const QString &id, MediaSessions::Command command) { m_sessions->send(id, command); }
    void toggleShuffle(const QString &id);
    // The order is none, list, track
    void cycleRepeat(const QString &id);
    void seek(const QString &id, double seconds) { m_sessions->seek(id, seconds); }
    // Selects the next player, or the previous one if direction is -1
    void switchPlayer(int direction);

    // The current Unix time in seconds
    static double now();

Q_SIGNALS:
    void changed();

private:
    void setApps(const QList<MediaApp> &apps, const QString &current, bool follow);
    void setTrack(const QString &id, const MediaTrack &track);
    MediaPlayer *find(const QString &id);
    // Calls work to change the player if it still exists
    void change(const QString &id, const std::function<void(MediaPlayer &)> &work);

    std::unique_ptr<MediaSessions> m_sessions;
    // In the order they were added
    QList<MediaPlayer> m_players;
    QString m_current;
    // The key is the number of the album art
    QHash<int, QByteArray> m_art;
    int m_lastArt = 0;
};
