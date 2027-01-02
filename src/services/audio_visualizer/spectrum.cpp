#include "services/audio_visualizer/spectrum.h"

#include <cmath>
#include <numbers>

namespace {

using Complex = std::complex<double>;

constexpr int BINS = Spectrum::BINS;
// Lower values are set to 0, because the bands would only approach it slowly
constexpr double SILENCE = 1e-3;
constexpr double HIGHEST_LEVEL = 4;
// The speeds below are values per frame at this frame rate. They are converted for other frame rates.
constexpr double REFERENCE_FPS = 60;
// Limits for the time between frames, so that the bands don't jump after a pause
constexpr double SHORTEST_FRAME = 1.0 / 240;
constexpr double LONGEST_FRAME = 0.25;
// Amplifies high frequencies, because they are weaker in music
constexpr double TILT = 0.85;
constexpr double LEVEL = 0.18;
// How much the gain changes per second
constexpr double GAIN_FALL = 1.32;
constexpr double GAIN_RISE = 0.066;
constexpr double GAIN_RISE_AT_FIRST = 6.6;
constexpr double LOWEST_GAIN = 1e-4;
constexpr double HIGHEST_GAIN = 1e7;

// Precalculated factors for the Fourier transform
struct Tables
{
    std::array<double, Spectrum::SAMPLES> window;
    std::array<int, BINS> reversed;
    // exp(-2 pi i k / SAMPLES)
    std::array<Complex, BINS> turns;

    Tables()
    {
        for (int i = 0; i < Spectrum::SAMPLES; ++i)
            window[i] = 0.5 - 0.5 * std::cos(2 * std::numbers::pi * i / (Spectrum::SAMPLES - 1));
        for (int i = 0; i < BINS; ++i) {
            int bits = 0;
            for (int bit = 1; bit < BINS; bit <<= 1)
                bits = (bits << 1) | ((i & bit) != 0 ? 1 : 0);
            reversed[i] = bits;
            turns[i] = std::polar(1.0, -2 * std::numbers::pi * i / Spectrum::SAMPLES);
        }
    }
};

double rateToSeconds(double rate)
{
    return -(1 / REFERENCE_FPS) / std::log(1 - rate);
}

double limited(double seconds)
{
    return std::clamp(seconds, SHORTEST_FRAME, LONGEST_FRAME);
}

} // namespace

// A Fourier transform of real samples. It uses a complex transform of half the size.
Spectrum::Magnitudes Spectrum::of(const Window &samples)
{
    static const Tables tables;
    std::array<Complex, BINS> values;
    for (int i = 0; i < BINS; ++i) {
        const int from = 2 * tables.reversed[i];
        values[i] = {samples[from] * tables.window[from], samples[from + 1] * tables.window[from + 1]};
    }
    for (int length = 2; length <= BINS; length *= 2) {
        const int half = length / 2;
        for (int start = 0; start < BINS; start += length) {
            for (int k = 0; k < half; ++k) {
                Complex &first = values[start + k], &second = values[start + k + half];
                const int turn = k * (SAMPLES / length);
                const Complex turned = second * tables.turns[turn];
                second = first - turned;
                first += turned;
            }
        }
    }
    Magnitudes magnitudes;
    for (int k = 0; k < BINS; ++k) {
        const Complex head = values[k], tail = std::conj(values[k != 0 ? BINS - k : 0]);
        const Complex even = (head + tail) * 0.5, odd = (head - tail) * Complex(0, -0.5);
        magnitudes[k] = std::abs(even + tables.turns[k] * odd) / SAMPLES;
    }
    return magnitudes;
}

SpectrumBands::SpectrumBands(const Settings &settings)
    : m_settings(settings)
{
    m_settings.count = std::clamp(settings.count, 2, 128);
    m_settings.sensitivity = std::clamp(settings.sensitivity, 0.1, 2.0);
    const double smoothness = std::clamp(settings.smoothness, 0.0, 1.0);
    m_rise = rateToSeconds(0.70 - smoothness * 0.45);
    m_fall = rateToSeconds(0.32 - smoothness * 0.26);
    reset();
    divide();
}

void SpectrumBands::setSampleRate(int rate)
{
    if (rate <= 0 || rate == m_settings.sampleRate)
        return;
    m_settings.sampleRate = rate;
    divide();
}

void SpectrumBands::reset()
{
    m_levels.assign(size_t(m_settings.count), 0);
}

bool SpectrumBands::isSilent() const
{
    return std::ranges::all_of(m_levels, [](double level) { return level == 0; });
}

QList<double> SpectrumBands::levels() const
{
    QList<double> levels;
    levels.reserve(qsizetype(m_levels.size()));
    for (const double level : m_levels)
        levels.append(std::min(level, 1.0));
    return levels;
}

QList<double> SpectrumBands::next(const Spectrum::Magnitudes &magnitudes, double seconds)
{
    const double time = limited(seconds);
    const double rise = 1 - std::exp(-time / m_rise), fall = 1 - std::exp(-time / m_fall);
    double loudest = 0;
    for (size_t i = 0; i < m_bands.size(); ++i) {
        const Band &band = m_bands[i];
        double sum = 0;
        for (int bin = band.first; bin < band.end; ++bin)
            sum += magnitudes[bin];
        const double target = sum * band.weight * m_settings.sensitivity * m_gain;
        double &level = m_levels[i];
        level += (target - level) * (target > level ? rise : fall);
        // This comparison also handles NaN
        level = level < HIGHEST_LEVEL ? level : HIGHEST_LEVEL;
        loudest = std::max(loudest, level);
    }
    // Don't include the sensitivity, because the gain would compensate for it
    if (m_settings.autoGain)
        adjustGain(loudest / m_settings.sensitivity, time);
    return levels();
}

QList<double> SpectrumBands::fade(double seconds)
{
    const double keep = std::exp(-limited(seconds) / m_fall);
    for (double &level : m_levels) {
        level *= keep;
        if (level <= SILENCE)
            level = 0;
    }
    return levels();
}

void SpectrumBands::adjustGain(double loudest, double seconds)
{
    if (loudest > 1) {
        m_finding = false;
        m_gain *= std::exp(-GAIN_FALL * seconds);
    } else {
        m_gain *= std::exp((GAIN_RISE + (m_finding ? GAIN_RISE_AT_FIRST : 0)) * seconds);
    }
    m_gain = std::clamp(m_gain, LOWEST_GAIN, HIGHEST_GAIN);
}

// The bands are spaced logarithmically, like the notes in music. The lowest ones would contain less than one frequency
// of the spectrum. They get one each, and the following bands are moved up.
void SpectrumBands::divide()
{
    const int count = m_settings.count;
    const double highestThere = m_settings.sampleRate / 2.0;
    const double lowest = std::max(1.0, m_settings.lowest);
    const double highest = std::max(lowest + 1, std::min(highestThere - 1, m_settings.highest));

    std::vector<double> edges(size_t(count) + 1);
    std::vector<int> first(size_t(count) + 1);
    for (int i = 0; i <= count; ++i) {
        edges[i] = highest * std::pow(lowest / highest, 1 - double(i) / count);
        if (i > 0 && edges[i - 1] >= edges[i])
            edges[i] = edges[i - 1] + double(m_settings.sampleRate) / Spectrum::SAMPLES;
        // Skip the first one, because it is a constant offset and not a sound
        first[i] = std::clamp(int(edges[i] / highestThere * BINS), 1, BINS);
        if (i > 0 && first[i] <= first[i - 1] && first[i - 1] < BINS)
            first[i] = first[i - 1] + 1;
    }
    m_bands.assign(size_t(count), {});
    for (int i = 0; i < count; ++i) {
        const int end = std::max(first[i] + 1, first[i + 1]);
        if (first[i] < BINS)
            m_bands[i] = {first[i], end, std::pow(edges[i + 1], TILT) * LEVEL / (end - first[i])};
    }
}
