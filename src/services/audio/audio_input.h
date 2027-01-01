#pragma once

#include "services/audio/audio_endpoint.h"

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The default microphone with its level, and a list of all other microphones
class AudioInput : public QObject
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

public:
    explicit AudioInput(QObject *parent = nullptr);
    explicit AudioInput(AudioEndpoint &endpoint, QObject *parent = nullptr);

    bool available() const { return m_endpoint.available(); }
    QString deviceName() const { return m_endpoint.name(); }
    QVariantList devices() const { return m_endpoint.devices(); }
    int volume() const { return m_endpoint.volume(); }
    bool muted() const { return m_endpoint.muted(); }

    // Mutes the microphone at 0 and unmutes it above
    Q_INVOKABLE void setVolume(int volume);
    Q_INVOKABLE void setMuted(bool muted) { m_endpoint.setMuted(muted); }
    Q_INVOKABLE void toggleMute() { setMuted(!muted()); }
    Q_INVOKABLE void setDevice(const QString &id) { m_endpoint.setDefault(id); }

Q_SIGNALS:
    void volumeChanged();
    void deviceChanged();

private:
    AudioEndpoint &m_endpoint;
};
