#pragma once

#include "services/audio/audio_endpoint.h"

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The default output device with its volume, the other output devices and the apps that play sound
class AudioOutput : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool available READ available NOTIFY deviceChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceChanged)
    // [{id, name, current}]
    Q_PROPERTY(QVariantList devices READ devices NOTIFY deviceChanged)
    // From 0 to 100
    Q_PROPERTY(int volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY volumeChanged)
    // [{key, pid, name, process, appId, volume, muted, icon}], updated by refreshApps()
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)

public:
    explicit AudioOutput(QObject *parent = nullptr);
    explicit AudioOutput(AudioEndpoint &endpoint, QObject *parent = nullptr);

    bool available() const { return m_endpoint.available(); }
    QString deviceName() const { return m_endpoint.name(); }
    QVariantList devices() const { return m_endpoint.devices(); }
    int volume() const { return m_endpoint.volume(); }
    bool muted() const { return m_endpoint.muted(); }
    QVariantList apps() const;

    Q_INVOKABLE void setVolume(int volume) { m_endpoint.setVolume(volume); }
    Q_INVOKABLE void setMuted(bool muted) { m_endpoint.setMuted(muted); }
    Q_INVOKABLE void toggleMute() { setMuted(!muted()); }
    Q_INVOKABLE void setDevice(const QString &id) { m_endpoint.setDefault(id); }
    // Runs in the background and emits appsChanged when it is done
    Q_INVOKABLE void refreshApps() { m_endpoint.refreshApps(); }
    Q_INVOKABLE void setAppVolume(int key, int volume) { m_endpoint.setAppVolume(key, volume); }
    Q_INVOKABLE void setAppMuted(int key, bool muted) { m_endpoint.setAppMuted(key, muted); }
    // Plays the default sound of Windows as feedback for the volume
    Q_INVOKABLE void beep();

Q_SIGNALS:
    void volumeChanged();
    void deviceChanged();
    void appsChanged();

private:
    AudioEndpoint &m_endpoint;
};
