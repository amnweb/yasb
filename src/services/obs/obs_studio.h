#pragma once

#include "services/obs/obs_connection.h"

#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// Provides the state of OBS Studio for a widget. Widgets with the same server share a connection. The maps have the
// same content as in ObsState.
class ObsStudio : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The WebSocket server from the OBS settings. The password can be empty.
    Q_PROPERTY(QString host MEMBER m_host NOTIFY settingsChanged)
    Q_PROPERTY(int port MEMBER m_port NOTIFY settingsChanged)
    Q_PROPERTY(QString password MEMBER m_password NOTIFY settingsChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY obsChanged)
    // The reason why OBS isn't connected, for example a wrong password. Empty if OBS just isn't running.
    Q_PROPERTY(QString error READ error NOTIFY obsChanged)
    Q_PROPERTY(QVariantMap recording READ recording NOTIFY obsChanged)
    Q_PROPERTY(QVariantMap streaming READ streaming NOTIFY obsChanged)
    Q_PROPERTY(QVariantMap replayBuffer READ replayBuffer NOTIFY obsChanged)
    Q_PROPERTY(bool virtualCam READ virtualCam NOTIFY obsChanged)
    Q_PROPERTY(bool studioMode READ studioMode NOTIFY obsChanged)
    Q_PROPERTY(QString scene READ scene NOTIFY obsChanged)
    Q_PROPERTY(QStringList scenes READ scenes NOTIFY obsChanged)
    Q_PROPERTY(QVariantMap microphone READ microphone NOTIFY obsChanged)
    Q_PROPERTY(QVariantMap desktopAudio READ desktopAudio NOTIFY obsChanged)

public:
    explicit ObsStudio(QObject *parent = nullptr);

    bool connected() const { return m_connection != nullptr && m_connection->isConnected(); }
    QString error() const { return m_connection != nullptr ? m_connection->error() : QString(); }
    QVariantMap recording() const { return state().recording; }
    QVariantMap streaming() const { return state().streaming; }
    QVariantMap replayBuffer() const { return state().replayBuffer; }
    bool virtualCam() const { return state().virtualCam; }
    bool studioMode() const { return state().studioMode; }
    QString scene() const { return state().scene; }
    QStringList scenes() const { return state().scenes; }
    QVariantMap microphone() const { return state().microphone; }
    QVariantMap desktopAudio() const { return state().desktopAudio; }

    Q_INVOKABLE void toggleRecord() { request(u"ToggleRecord"_s); }
    Q_INVOKABLE void toggleRecordPause() { request(u"ToggleRecordPause"_s); }
    Q_INVOKABLE void toggleStream() { request(u"ToggleStream"_s); }
    Q_INVOKABLE void toggleVirtualCam() { request(u"ToggleVirtualCam"_s); }
    Q_INVOKABLE void toggleStudioMode();
    Q_INVOKABLE void toggleReplayBuffer() { request(u"ToggleReplayBuffer"_s); }
    Q_INVOKABLE void saveReplay() { request(u"SaveReplayBuffer"_s); }
    Q_INVOKABLE void showScene(const QString &name);
    Q_INVOKABLE void toggleMicrophone() { toggleMute(microphone()); }
    Q_INVOKABLE void toggleDesktopAudio() { toggleMute(desktopAudio()); }
    // Requests the replay buffer and the audio inputs, because OBS doesn't report changes of their settings
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void settingsChanged();
    void obsChanged();
    void replaySaved(const QString &path);

private:
    void join();
    const ObsState &state() const;
    void request(const QString &type, const QJsonObject &data = {});
    void toggleMute(const QVariantMap &input);

    QString m_host = u"localhost"_s;
    int m_port = 4455;
    QString m_password;
    std::shared_ptr<ObsConnection> m_connection;
    QTimer m_join;
};
