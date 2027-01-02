#pragma once

#include "services/media/media_player.h"

#include <QObject>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

// The current player of Windows, or the one selected with switchSession()
class NowPlaying : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // How often position is updated during playback, in milliseconds
    Q_PROPERTY(int positionInterval READ positionInterval WRITE setPositionInterval NOTIFY positionIntervalChanged)
    // Whether there is a player. If this is false, all other properties are empty.
    Q_PROPERTY(bool available READ available NOTIFY playerChanged)
    Q_PROPERTY(int sessionCount READ sessionCount NOTIFY playerChanged)
    Q_PROPERTY(QString appId READ appId NOTIFY playerChanged)
    Q_PROPERTY(QString appName READ appName NOTIFY playerChanged)
    // The file name of the program
    Q_PROPERTY(QString process READ process NOTIFY playerChanged)
    Q_PROPERTY(QString title READ title NOTIFY playerChanged)
    Q_PROPERTY(QString artist READ artist NOTIFY playerChanged)
    Q_PROPERTY(QString albumTitle READ albumTitle NOTIFY playerChanged)
    // The URL of an image. Can be empty.
    Q_PROPERTY(QString thumbnail READ thumbnail NOTIFY playerChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playerChanged)
    // Both values are in seconds
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY playerChanged)
    Q_PROPERTY(bool canPlayPause READ canPlayPause NOTIFY playerChanged)
    Q_PROPERTY(bool canPrevious READ canPrevious NOTIFY playerChanged)
    Q_PROPERTY(bool canNext READ canNext NOTIFY playerChanged)
    Q_PROPERTY(bool canSeek READ canSeek NOTIFY playerChanged)
    Q_PROPERTY(bool canShuffle READ canShuffle NOTIFY playerChanged)
    Q_PROPERTY(bool canRepeat READ canRepeat NOTIFY playerChanged)
    Q_PROPERTY(bool shuffle READ shuffle NOTIFY playerChanged)
    // none, track or list
    Q_PROPERTY(QString repeat READ repeat NOTIFY playerChanged)

public:
    explicit NowPlaying(QObject *parent = nullptr);

    int positionInterval() const { return m_ticker.interval(); }
    void setPositionInterval(int interval);
    bool available() const { return m_player.has_value(); }
    int sessionCount() const { return m_count; }
    QString appId() const { return player().app.id; }
    QString appName() const { return player().app.name; }
    QString process() const { return player().app.process; }
    QString title() const { return player().title; }
    QString artist() const { return player().artist; }
    QString albumTitle() const { return player().album; }
    QString thumbnail() const;
    bool playing() const { return player().playback.playing; }
    double position() const;
    double duration() const { return player().duration; }
    bool canPlayPause() const { return available() && player().playback.canPlayPause; }
    bool canPrevious() const { return available() && player().playback.canPrevious; }
    bool canNext() const { return available() && player().playback.canNext; }
    bool canSeek() const { return player().playback.canSeek && duration() > 0; }
    bool canShuffle() const { return player().playback.canShuffle; }
    bool canRepeat() const { return player().playback.canRepeat; }
    bool shuffle() const { return player().playback.shuffle; }
    QString repeat() const { return player().playback.repeat; }

    Q_INVOKABLE void playPause();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void next();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void toggleShuffle();
    Q_INVOKABLE void cycleRepeat();
    // Selects the next player, or the previous one if direction is -1
    Q_INVOKABLE void switchSession(int direction);
    // Activates the window of the player
    Q_INVOKABLE void openApp();

Q_SIGNALS:
    void playerChanged();
    void positionChanged();
    void positionIntervalChanged();

private:
    void read();
    const MediaPlayer &player() const;

    std::optional<MediaPlayer> m_player;
    int m_count = 0;
    QTimer m_ticker;
};
