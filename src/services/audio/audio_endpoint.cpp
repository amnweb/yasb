#include "services/audio/audio_endpoint.h"

#include <QCoreApplication>
#include <QPointer>

AudioEndpoint &AudioEndpoint::output()
{
    static QPointer<AudioEndpoint> endpoint;
    if (endpoint == nullptr)
        endpoint = new AudioEndpoint(std::bind_front(AudioDevice::ofWindows, AudioFlow::Output), qApp);
    return *endpoint;
}

AudioEndpoint &AudioEndpoint::input()
{
    static QPointer<AudioEndpoint> endpoint;
    if (endpoint == nullptr)
        endpoint = new AudioEndpoint(std::bind_front(AudioDevice::ofWindows, AudioFlow::Input), qApp);
    return *endpoint;
}

AudioEndpoint::AudioEndpoint(const MakeDevice &makeDevice, QObject *parent)
    : QObject(parent)
{
    const auto open = [this] { ask([](AudioRequest &request) { request.open = true; }); };
    m_reopen.setSingleShot(true);
    m_reopen.setInterval(20);
    connect(&m_reopen, &QTimer::timeout, this, open);
    const auto onGuiThread = [self = QPointer(this)](void (*work)(AudioEndpoint &)) {
        return [self, work] {
            background::post([self, work] {
                if (self)
                    work(*self);
            });
        };
    };
    m_device = makeDevice({
        .deviceChanged = onGuiThread([](AudioEndpoint &self) { self.m_reopen.start(); }),
        .levelChanged = onGuiThread([](AudioEndpoint &self) { self.ask([](AudioRequest &) {}); }),
    });
    open();
}

AudioEndpoint::~AudioEndpoint()
{
    // Closing the device can block as well, so the last reference is released on the worker thread
    m_worker.submit([device = std::move(m_device)] {});
}

void AudioEndpoint::setVolume(int volume)
{
    if (!available())
        return;
    m_level.volume = std::clamp(volume, 0, 100);
    ask([this](AudioRequest &request) { request.change.volume = m_level.volume; });
    emit volumeChanged();
}

void AudioEndpoint::setMuted(bool muted)
{
    if (!available())
        return;
    m_level.muted = muted;
    ask([muted](AudioRequest &request) { request.change.muted = muted; });
    emit volumeChanged();
}

void AudioEndpoint::setAppVolume(int key, int volume)
{
    const auto app = std::ranges::find(m_apps, key, &AudioApp::key);
    if (app == m_apps.end())
        return;
    app->level.volume = std::clamp(volume, 0, 100);
    ask([&](AudioRequest &request) { request.appChanges[key].volume = app->level.volume; });
    // Don't emit appsChanged here. The slider already shows the new value, and a new list would recreate it while it is
    // dragged.
}

void AudioEndpoint::setAppMuted(int key, bool muted)
{
    const auto app = std::ranges::find(m_apps, key, &AudioApp::key);
    if (app == m_apps.end())
        return;
    app->level.muted = muted;
    ask([&](AudioRequest &request) { request.appChanges[key].muted = muted; });
    emit appsChanged();
}

void AudioEndpoint::setDefault(const QString &id)
{
    // Windows reports the change through deviceChanged
    ask([&](AudioRequest &request) { request.newDefault = id; });
}

void AudioEndpoint::refreshApps()
{
    ask([](AudioRequest &request) { request.readApps = true; });
}

template<typename Add>
void AudioEndpoint::ask(Add add)
{
    if (!m_next)
        m_next.emplace();
    add(*m_next);
    if (!m_asking)
        send();
}

void AudioEndpoint::send()
{
    m_asking = true;
    m_worker.submit(background::withAnswer(
        this, [device = m_device, request = *std::exchange(m_next, std::nullopt)] { return device->answer(request); },
        [this](const AudioAnswer &answer, const QString &) { receive(answer); }, u"Could not use an audio device"_s));
}

void AudioEndpoint::receive(const AudioAnswer &answer)
{
    // Changes made after the request was sent are newer than this answer, so they win
    const AudioRequest since = m_next.value_or(AudioRequest());
    m_asking = false;
    if (m_next)
        send();

    const AudioLevel level = since.change.on(answer.level.value_or(m_level));
    const bool isNewLevel = std::exchange(m_level, level) != level;
    const bool isNewDevice = answer.device && *answer.device != m_info;
    if (isNewDevice)
        m_info = *answer.device;
    if (answer.apps) {
        m_apps = *answer.apps;
        for (AudioApp &app : m_apps)
            app.level = since.appChanges.value(app.key).on(app.level);
    }
    if (isNewDevice)
        emit deviceChanged();
    if (isNewLevel)
        emit volumeChanged();
    if (answer.apps)
        emit appsChanged();
}
