#include "services/audio/audio_input.h"

AudioInput::AudioInput(QObject *parent)
    : AudioInput(AudioEndpoint::input(), parent)
{
}

AudioInput::AudioInput(AudioEndpoint &endpoint, QObject *parent)
    : QObject(parent)
    , m_endpoint(endpoint)
{
    connect(&m_endpoint, &AudioEndpoint::volumeChanged, this, &AudioInput::volumeChanged);
    connect(&m_endpoint, &AudioEndpoint::deviceChanged, this, &AudioInput::deviceChanged);
}

void AudioInput::setVolume(int volume)
{
    m_endpoint.setVolume(volume);
    if (const bool silent = m_endpoint.volume() == 0; silent != muted())
        setMuted(silent);
}
