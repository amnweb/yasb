#pragma once

#include "services/audio_visualizer/spectrum.h"

#include <QFlags>
#include <QMap>
#include <QString>

#include <functional>
#include <memory>

// A single channel, or the average of both
enum class AudioChannel { Left = 1, Right = 2, Average = 4 };
Q_DECLARE_FLAGS(AudioChannels, AudioChannel)
Q_DECLARE_OPERATORS_FOR_FLAGS(AudioChannels)
using AudioSpectra = QMap<AudioChannel, Spectrum::Magnitudes>;

// Captures the sound of an output device on its own thread until the object is destroyed. If the device changes or
// fails, it is opened again.
class LoopbackCapture
{
public:
    // These functions are called on the capture thread
    struct Receiver
    {
        std::function<void(int rate)> sampleRate;
        std::function<void()> started;
        // Also called after a short silence, for example if the app was muted
        std::function<void()> stopped;
        std::function<void(const AudioSpectra &spectra)> frame;
    };
    struct Demand
    {
        // Maximum number of frames per second
        int framerate = 60;
        // Empty if no visualizer is visible, so that nothing has to be calculated. The playback state is always
        // reported.
        AudioChannels channels;

        bool operator==(const Demand &) const = default;
    };

    // device is the full name of a device or "auto" for the default device. If a device isn't available, the default
    // device is used.
    LoopbackCapture(const QString &device, const Receiver &receiver);
    ~LoopbackCapture();
    Q_DISABLE_COPY_MOVE(LoopbackCapture)

    void setDemand(const Demand &demand);
    // Must be called after each frame. The next one is only sent after that, so that frames don't pile up while the GUI
    // thread is busy.
    void frameArrived();

private:
    class Thread;

    // The thread also owns this until it ends, because YASB doesn't wait for it
    std::shared_ptr<Thread> m_thread;
};
