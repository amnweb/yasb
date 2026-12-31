#pragma once

#include "core/background.h"
#include "services/audio/audio_device.h"

#include <QObject>
#include <QTimer>

// The default output device or the default microphone, shared by all widgets.
//
// All Windows calls run on a worker thread, and this class stores the last values for the GUI thread. If the audio
// service or a driver hangs, the widgets show old values but stay responsive.
class AudioEndpoint : public QObject
{
    Q_OBJECT

public:
    using MakeDevice = std::function<std::shared_ptr<AudioDevice>(const AudioEvents &)>;

    static AudioEndpoint &output();
    static AudioEndpoint &input();

    explicit AudioEndpoint(const MakeDevice &makeDevice, QObject *parent = nullptr);
    ~AudioEndpoint() override;

    // False until the device has been opened
    bool available() const { return m_info.available; }
    QString name() const { return m_info.name; }
    // [{id, name, current}]
    QVariantList devices() const { return m_info.devices; }
    // From 0 to 100
    int volume() const { return m_level.volume; }
    bool muted() const { return m_level.muted; }
    // The result of the last refreshApps()
    const QList<AudioApp> &apps() const { return m_apps; }

    // The new value is visible immediately, before Windows has applied it
    void setVolume(int volume);
    void setMuted(bool muted);
    void setAppVolume(int key, int volume);
    void setAppMuted(int key, bool muted);

    void setDefault(const QString &id);
    void refreshApps();

Q_SIGNALS:
    void volumeChanged();
    void deviceChanged();
    void appsChanged();

private:
    template<typename Add>
    void ask(Add add);
    void send();
    void receive(const AudioAnswer &answer);

    std::shared_ptr<AudioDevice> m_device;
    background::Worker m_worker;
    // Only one request runs at a time. Changes made in the meantime are merged into m_next, so nothing piles up while a
    // device hangs, and dragging a slider only sets the latest volume.
    bool m_asking = false;
    std::optional<AudioRequest> m_next;

    AudioDeviceInfo m_info;
    AudioLevel m_level;
    QList<AudioApp> m_apps;
    // Windows reports one change several times
    QTimer m_reopen;
};
