#pragma once

#include "services/audio_visualizer/loopback_capture.h"

#include <QHash>
#include <QObject>

// Captures the sound of an output device for all visualizers that use this device
class AudioCapture : public QObject
{
    Q_OBJECT

public:
    // The parameter is described in LoopbackCapture
    explicit AudioCapture(const QString &device);

    int sampleRate() const { return m_sampleRate; }
    bool isPlaying() const { return m_playing; }
    // Returns silence until the first frame has arrived
    Spectrum::Magnitudes spectrum(AudioChannel channel) const { return m_spectra.value(channel, {}); }

    // Sets what a visualizer needs. Without channels, it isn't visible at the moment.
    void setDemand(const QObject *visualizer, const LoopbackCapture::Demand &demand);
    void leave(const QObject *visualizer);
    // The combined demand of all visualizers
    LoopbackCapture::Demand demand() const;

    // Only affects new instances. Tests turn this off and call the functions below directly.
    static void setListening(bool listening);
    void setSampleRate(int rate);
    void setPlaying(bool playing);
    void show(const AudioSpectra &spectra);

Q_SIGNALS:
    void sampleRateChanged(int rate);
    void playingChanged(bool playing);
    void frame();

private:
    int m_sampleRate = 48000;
    bool m_playing = false;
    AudioSpectra m_spectra;
    QHash<const QObject *, LoopbackCapture::Demand> m_demands;
    std::unique_ptr<LoopbackCapture> m_capture;
};
