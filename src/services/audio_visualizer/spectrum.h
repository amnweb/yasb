#pragma once

#include <QList>

#include <array>
#include <complex>
#include <vector>

// Calculates the strength of the frequencies in a short piece of audio
class Spectrum
{
public:
    // The number of samples (a power of two) and of the resulting frequencies, which are evenly spaced up to half the
    // sample rate
    static constexpr int SAMPLES = 512;
    static constexpr int BINS = SAMPLES / 2;
    using Window = std::array<double, SAMPLES>;
    using Magnitudes = std::array<double, BINS>;

    static Magnitudes of(const Window &samples);
};

// The bands of a visualizer from low to high, with values from 0 to 1. They rise and fall smoothly.
class SpectrumBands
{
public:
    struct Settings
    {
        // From 2 to 128
        int count = 24;
        int sampleRate = 48000;
        double lowest = 50;
        double highest = 12000;
        // From 0.1 to 2
        double sensitivity = 1;
        // From 0 to 1
        double smoothness = 0.55;
        // Changes the gain until the loudest band is near the maximum
        bool autoGain = false;
    };

    explicit SpectrumBands(const Settings &settings);

    int count() const { return m_settings.count; }
    void setSampleRate(int rate);
    // Returns the bands after the given number of seconds with this spectrum
    QList<double> next(const Spectrum::Magnitudes &magnitudes, double seconds);
    // Returns the bands after the given number of seconds of silence
    QList<double> fade(double seconds);
    bool isSilent() const;
    // Resets all bands to 0 immediately
    void reset();

private:
    // The range of indices in Magnitudes that belongs to the band. Empty if first equals end.
    struct Band
    {
        int first = 0;
        int end = 0;
        double weight = 0;
    };

    void divide();
    void adjustGain(double loudest, double seconds);
    QList<double> levels() const;

    Settings m_settings;
    // The time for rising and falling, in seconds
    double m_rise;
    double m_fall;
    std::vector<Band> m_bands;
    // Not limited to 1, because autoGain needs to know how much the level is too high
    std::vector<double> m_levels;
    double m_gain = 1;
    // The gain rises quickly until a band has reached the maximum for the first time
    bool m_finding = true;
};
