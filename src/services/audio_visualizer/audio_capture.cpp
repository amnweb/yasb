#include "services/audio_visualizer/audio_capture.h"

#include "core/background.h"

namespace {

bool listens = true;

} // namespace

AudioCapture::AudioCapture(const QString &device)
{
    if (!listens)
        return;
    // Runs on the GUI thread, and only if this object still exists
    const auto tell = [self = QPointer(this)](auto work) {
        background::post([self, work] {
            if (self)
                work(self.data());
        });
    };
    m_capture = std::make_unique<LoopbackCapture>(
        device,
        LoopbackCapture::Receiver{
            .sampleRate = [tell](int rate) { tell([rate](AudioCapture *self) { self->setSampleRate(rate); }); },
            .started = [tell] { tell([](AudioCapture *self) { self->setPlaying(true); }); },
            .stopped = [tell] { tell([](AudioCapture *self) { self->setPlaying(false); }); },
            .frame =
                [tell](const AudioSpectra &spectra) { tell([spectra](AudioCapture *self) { self->show(spectra); }); }});
}

void AudioCapture::setListening(bool listening)
{
    listens = listening;
}

void AudioCapture::setDemand(const QObject *visualizer, const LoopbackCapture::Demand &demand)
{
    m_demands.insert(visualizer, demand);
    if (m_capture != nullptr)
        m_capture->setDemand(this->demand());
}

void AudioCapture::leave(const QObject *visualizer)
{
    m_demands.remove(visualizer);
    if (m_capture != nullptr)
        m_capture->setDemand(demand());
}

LoopbackCapture::Demand AudioCapture::demand() const
{
    LoopbackCapture::Demand all{.framerate = 1};
    for (const LoopbackCapture::Demand &demand : m_demands) {
        all.framerate = std::max(all.framerate, demand.framerate);
        all.channels |= demand.channels;
    }
    return all;
}

void AudioCapture::setSampleRate(int rate)
{
    m_sampleRate = rate;
    emit sampleRateChanged(rate);
}

void AudioCapture::setPlaying(bool playing)
{
    m_playing = playing;
    if (!playing)
        m_spectra.clear();
    emit playingChanged(playing);
}

void AudioCapture::show(const AudioSpectra &spectra)
{
    m_spectra = spectra;
    if (m_capture != nullptr)
        m_capture->frameArrived();
    emit frame();
}
