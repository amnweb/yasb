#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QWebSocket>

// The state of OBS Studio. Durations are in milliseconds.
struct ObsState
{
    // {active, paused, duration}
    QVariantMap recording;
    // {active, reconnecting, duration, congestion, skippedFrames, totalFrames}. congestion is between 0 and 1.
    QVariantMap streaming;
    // {available, active}
    QVariantMap replayBuffer;
    bool virtualCam = false;
    bool studioMode = false;
    // The scene that is recorded and streamed
    QString scene;
    QStringList scenes;
    // {name, muted}. name is empty if there is no microphone.
    QVariantMap microphone;
    QVariantMap desktopAudio;

    // Creates a state where nothing is active
    ObsState();
    bool operator==(const ObsState &) const = default;
};

// A connection to the WebSocket server of OBS (obs-websocket 5). It tries to connect again while OBS isn't running.
class ObsConnection : public QObject
{
    Q_OBJECT

public:
    struct Key
    {
        QString host;
        int port;
        QString password;

        auto operator<=>(const Key &) const = default;
    };

    explicit ObsConnection(const Key &key);
    ~ObsConnection() override;

    bool isConnected() const { return m_connected; }
    // The reason why there is no connection. Empty if OBS just isn't running.
    QString error() const { return m_error; }
    const ObsState &state() const { return m_state; }

    void request(const QString &type, const QJsonObject &data = {}, const QString &id = {});
    // Requests everything that OBS doesn't report automatically when it changes
    void askAvailable();

    // Calculates the response to the authentication challenge of OBS
    static QString authentication(const QString &password, const QString &salt, const QString &challenge);

Q_SIGNALS:
    void changed();
    void replaySaved(const QString &path);

private:
    void send(int operation, const QJsonObject &data);
    void lost();
    void read(const QString &text);
    void greeted(const QJsonObject &hello);
    void identified();
    // Handles an event or the response to a request
    void apply(const QString &type, const QJsonObject &data);

    Key m_key;
    bool m_connected = false;
    QString m_error;
    ObsState m_state;
    QTimer m_retry;
    // Requests the duration of the recording and the stream
    QTimer m_times;
    QWebSocket m_socket;
};
