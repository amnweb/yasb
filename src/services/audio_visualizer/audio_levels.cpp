#include "services/audio_visualizer/audio_levels.h"

#include "services/audio_visualizer/audio_capture.h"
#include "services/common/shared.h"

namespace {

AudioChannel channelNamed(const QString &name)
{
    return name == u"left"_s ? AudioChannel::Left : name == u"right"_s ? AudioChannel::Right : AudioChannel::Average;
}

} // namespace

AudioLevels::AudioLevels(QObject *parent)
    : QObject(parent)
{
    // QML sets the options one after another when it creates this object
    m_start.setSingleShot(true);
    connect(&m_start, &QTimer::timeout, this, &AudioLevels::start);
    connect(this, &AudioLevels::settingsChanged, &m_start, [this] { m_start.start(0); });
    m_start.start(0);
    connect(&m_fade, &QTimer::timeout, this, &AudioLevels::fade);
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, [this] { setPlaying(false); });
}

AudioLevels::~AudioLevels()
{
    if (m_capture != nullptr)
        m_capture->leave(this);
}

void AudioLevels::start()
{
    m_fade.stop();
    m_idle.stop();
    // Get the new capture before releasing the old one, so that it keeps running if both are the same
    const std::shared_ptr<AudioCapture> before = std::exchange(m_capture, sharedFor<AudioCapture>(m_source));
    if (before != nullptr) {
        before->disconnect(this);
        before->leave(this);
    }

    const int count = std::clamp(m_bands, 2, 128);
    const int right = m_stereo ? std::max(2, count / 2) : 0;
    SpectrumBands::Settings settings{.count = std::max(2, count - right),
                                     .sampleRate = m_capture->sampleRate(),
                                     .lowest = double(std::max(20, std::min(m_freqMin, m_freqMax - 1))),
                                     .highest = double(std::min(24000, m_freqMax)),
                                     .sensitivity = m_sensitivity / 50.0,
                                     .smoothness = m_smoothness / 100.0,
                                     .autoGain = m_autoGain};
    m_first.emplace(settings);
    m_right.reset();
    if (m_stereo) {
        settings.count = right;
        m_right.emplace(settings);
    }
    m_fade.setInterval(std::max(8, 1000 / std::clamp(m_framerate, 1, 240)));
    m_idle.setInterval(std::max(100, m_idleAfter));
    m_lastFrame.invalidate();
    reset();

    connect(m_capture.get(), &AudioCapture::frame, this, &AudioLevels::showFrame);
    connect(m_capture.get(), &AudioCapture::playingChanged, this, &AudioLevels::soundChanged);
    connect(m_capture.get(), &AudioCapture::sampleRateChanged, this, [this](int rate) {
        m_first->setSampleRate(rate);
        if (m_right)
            m_right->setSampleRate(rate);
    });
    tellDemand();
    soundChanged(m_capture->isPlaying());
}

void AudioLevels::tellDemand()
{
    if (m_capture == nullptr)
        return;
    LoopbackCapture::Demand demand{.framerate = std::clamp(m_framerate, 1, 240)};
    if (m_running && m_stereo)
        demand.channels = AudioChannel::Left | AudioChannel::Right;
    else if (m_running)
        demand.channels = channelNamed(m_monoChannel);
    m_capture->setDemand(this, demand);
}

void AudioLevels::setRunning(bool running)
{
    if (running == m_running)
        return;
    m_running = running;
    tellDemand();
    if (!running) {
        m_fade.stop();
        reset();
    }
}

void AudioLevels::setLevels(const QList<double> &levels)
{
    if (levels == m_levels)
        return;
    m_levels = levels;
    emit levelsChanged();
}

void AudioLevels::setLevels(QList<double> left, QList<double> right)
{
    // Both channels are sorted from low to high. In stereo, the low frequencies are in the middle.
    if (m_right && m_reverse)
        std::ranges::reverse(right);
    else if (m_right || m_reverse)
        std::ranges::reverse(left);
    setLevels(left + right);
}

void AudioLevels::reset()
{
    if (!m_first)
        return;
    m_first->reset();
    if (m_right)
        m_right->reset();
    setLevels(QList<double>(m_first->count() + (m_right ? m_right->count() : 0), 0));
}

double AudioLevels::secondsSinceLast()
{
    const double seconds = m_lastFrame.isValid() ? double(m_lastFrame.nsecsElapsed()) / 1e9
                                                 : 1.0 / std::clamp(m_framerate, 1, 240);
    m_lastFrame.start();
    return seconds;
}

void AudioLevels::showFrame()
{
    // Frames arrive at the rate of the fastest visualizer, so skip the ones this visualizer doesn't need
    if (!m_running
        || (!m_fade.isActive() && m_lastFrame.isValid()
            && m_lastFrame.nsecsElapsed() < 1'000'000'000 / std::clamp(m_framerate, 1, 240)))
        return;
    m_fade.stop();
    const double seconds = secondsSinceLast();
    if (!m_right) {
        setLevels(m_first->next(m_capture->spectrum(channelNamed(m_monoChannel)), seconds), {});
        return;
    }
    const QList<double> left = m_first->next(m_capture->spectrum(AudioChannel::Left), seconds);
    setLevels(left, m_right->next(m_capture->spectrum(AudioChannel::Right), seconds));
}

// Lets the bands fall to zero when the sound stops, instead of freezing them
void AudioLevels::fade()
{
    const double seconds = secondsSinceLast();
    const QList<double> left = m_first->fade(seconds);
    setLevels(left, m_right ? m_right->fade(seconds) : QList<double>());
    if (m_first->isSilent() && (!m_right || m_right->isSilent()))
        m_fade.stop();
}

void AudioLevels::soundChanged(bool sound)
{
    if (sound) {
        m_idle.stop();
        setPlaying(true);
        return;
    }
    if (m_running)
        m_fade.start();
    m_idle.start();
}

void AudioLevels::setPlaying(bool playing)
{
    if (playing == m_playing)
        return;
    m_playing = playing;
    emit playingChanged();
}
