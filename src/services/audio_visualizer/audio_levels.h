#pragma once

#include "services/audio_visualizer/spectrum.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>
#include <optional>

class AudioCapture;

// Calculates the levels of the frequency bands of an output device for a visualizer
class AudioLevels : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // "auto" for the default output device, or the full name of a device
    Q_PROPERTY(QString source MEMBER m_source NOTIFY settingsChanged)
    // The number of bands. In stereo, every channel gets half of them.
    Q_PROPERTY(int bands MEMBER m_bands NOTIFY settingsChanged)
    Q_PROPERTY(bool stereo MEMBER m_stereo NOTIFY settingsChanged)
    // The source if stereo is off: average, left or right
    Q_PROPERTY(QString monoChannel MEMBER m_monoChannel NOTIFY settingsChanged)
    // Sorts the bands from high to low. In stereo, the low frequencies are at the edges instead of the middle.
    Q_PROPERTY(bool reverse MEMBER m_reverse NOTIFY settingsChanged)
    // From 0 to 100. With autoGain, it sets how high the loudest bands go. Otherwise 50 is the original level and 100
    // twice as high.
    Q_PROPERTY(int sensitivity MEMBER m_sensitivity NOTIFY settingsChanged)
    // From 0 to 100. Higher values are slower.
    Q_PROPERTY(int smoothness MEMBER m_smoothness NOTIFY settingsChanged)
    // Adjusts the level, so that quiet and loud music looks the same
    Q_PROPERTY(bool autoGain MEMBER m_autoGain NOTIFY settingsChanged)
    // In Hz
    Q_PROPERTY(int freqMin MEMBER m_freqMin NOTIFY settingsChanged)
    Q_PROPERTY(int freqMax MEMBER m_freqMax NOTIFY settingsChanged)
    // Maximum number of updates per second
    Q_PROPERTY(int framerate MEMBER m_framerate NOTIFY settingsChanged)
    // After how many milliseconds of silence playing becomes false
    Q_PROPERTY(int idleAfter MEMBER m_idleAfter NOTIFY settingsChanged)
    // False while the visualizer isn't visible. playing is still updated.
    Q_PROPERTY(bool running READ running WRITE setRunning)
    // All values are between 0 and 1
    Q_PROPERTY(QVariantList levels READ levels NOTIFY levelsChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)

public:
    explicit AudioLevels(QObject *parent = nullptr);
    ~AudioLevels() override;

    bool running() const { return m_running; }
    void setRunning(bool running);
    QVariantList levels() const { return {m_levels.begin(), m_levels.end()}; }
    bool playing() const { return m_playing; }

Q_SIGNALS:
    void settingsChanged();
    void levelsChanged();
    void playingChanged();

private:
    void start();
    void tellDemand();
    void setLevels(const QList<double> &levels);
    // The left and right half, or only one list in mono
    void setLevels(QList<double> left, QList<double> right);
    void reset();
    void soundChanged(bool sound);
    void showFrame();
    void fade();
    // The time since the last call. The bands move depending on the time and not on the number of frames.
    double secondsSinceLast();
    void setPlaying(bool playing);

    QString m_source = u"auto"_s;
    int m_bands = 24;
    bool m_stereo = false;
    QString m_monoChannel = u"average"_s;
    bool m_reverse = false;
    int m_sensitivity = 50;
    int m_smoothness = 55;
    bool m_autoGain = true;
    int m_freqMin = 50;
    int m_freqMax = 12000;
    int m_framerate = 60;
    int m_idleAfter = 2000;
    bool m_running = true;

    QTimer m_start;
    QTimer m_fade;
    QTimer m_idle;
    QElapsedTimer m_lastFrame;
    std::shared_ptr<AudioCapture> m_capture;
    // The left channel, or the only one in mono
    std::optional<SpectrumBands> m_first;
    std::optional<SpectrumBands> m_right;
    QList<double> m_levels = QList<double>(24, 0);
    bool m_playing = false;
};
