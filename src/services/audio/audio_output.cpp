#include "services/audio/audio_output.h"

#include "icons/icon_service.h"
#include "win/windows.h"

AudioOutput::AudioOutput(QObject *parent)
    : AudioOutput(AudioEndpoint::output(), parent)
{
}

AudioOutput::AudioOutput(AudioEndpoint &endpoint, QObject *parent)
    : QObject(parent)
    , m_endpoint(endpoint)
{
    connect(&m_endpoint, &AudioEndpoint::volumeChanged, this, &AudioOutput::volumeChanged);
    connect(&m_endpoint, &AudioEndpoint::deviceChanged, this, &AudioOutput::deviceChanged);
    connect(&m_endpoint, &AudioEndpoint::appsChanged, this, &AudioOutput::appsChanged);
    // The icon URLs contain a revision number, so this makes QML reload the icons
    connect(&IconService::instance(), &IconService::changed, this, [this] {
        if (!m_endpoint.apps().isEmpty())
            emit appsChanged();
    });
}

QVariantList AudioOutput::apps() const
{
    QVariantList apps;
    for (const AudioApp &app : m_endpoint.apps()) {
        apps.append(QVariantMap{
            {u"key"_s, app.key},
            {u"pid"_s, int(app.process)},
            {u"name"_s, app.name},
            {u"process"_s, app.program},
            {u"appId"_s, app.appId},
            {u"volume"_s, app.level.volume},
            {u"muted"_s, app.level.muted},
            {u"icon"_s, IconSource::process(app.process).url(IconService::instance().revision())},
        });
    }
    return apps;
}

void AudioOutput::beep()
{
    MessageBeep(MB_OK);
}
