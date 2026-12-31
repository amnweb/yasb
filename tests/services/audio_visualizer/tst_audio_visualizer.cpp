#include "services/audio_visualizer/audio_capture.h"
#include "services/audio_visualizer/audio_levels.h"
#include "services/common/shared.h"
#include "support/testing.h"

#include <cmath>

using Channels = AudioChannels;

class TestAudioVisualizer : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        AudioCapture::setListening(false);
        // A loud mix of a low and a high tone
        Spectrum::Window samples;
        for (int i = 0; i < Spectrum::SAMPLES; ++i)
            samples[i] = 0.6 * std::sin(i * 0.05) + 0.3 * std::sin(i * 0.9);
        m_tone = Spectrum::of(samples);
    }

    // Pairs of frequency bin and magnitude
    void theSpectrumHasTheTones()
    {
        const QList<std::pair<int, double>> expected{{0, 6.4758e-05},  {1, 0.000324656},  {4, 0.149191364},
                                                     {5, 0.083421643}, {73, 0.069500661}, {200, 1.3e-08}};
        for (const auto &[bin, magnitude] : expected)
            QVERIFY2(std::abs(m_tone[bin] - magnitude) < 1e-8, qPrintable(QString::number(m_tone[bin], 'g', 12)));
    }

    void theBandsRiseAndFadeByTime()
    {
        SpectrumBands automatic({.count = 8, .autoGain = true});
        QList<double> levels = after(20, automatic);
        compare(levels, {0.002116, 0.017447, 1, 1, 0.004314, 0.000381, 0.000617, 0.948802});
        compare(automatic.fade(0.03), {0.00149, 0.012287, 0.982054, 1, 0.003038, 0, 0, 0.668183});
        for (int i = 0; i < 100 && !automatic.isSilent(); ++i)
            automatic.fade(0.03);
        QVERIFY(automatic.isSilent());

        SpectrumBands wide(
            {.count = 24, .sampleRate = 44100, .lowest = 20, .highest = 24000, .sensitivity = 1.5, .smoothness = 0.9});
        levels = after(20, wide);
        compare(levels.first(6), {0.001432, 0.008456, 0.483827, 1, 0.992817, 0.034229});
        compare(levels.last(6), {0.000773, 1, 0.00931, 0.000207, 0.000041, 0.000012});

        SpectrumBands many({.count = 128});
        levels = after(20, many);
        compare(levels.first(3) + levels.sliced(60, 3) + levels.last(3),
                {0.001685, 0.00805, 0.372746, 0.000489, 0.000659, 0.000908, 0.000085, 0.000084, 0.000082});
    }

    void optionsSetAfterItIsMadeStartItOnce()
    {
        auto levels = std::make_unique<AudioLevels>();
        levels->setProperty("source", u"Speakers"_s);
        levels->setProperty("bands", 32);
        levels->setProperty("monoChannel", u"left"_s);
        levels->setProperty("framerate", 30);
        QTest::qWait(5);
        const auto capture = sharedFor<AudioCapture>(u"Speakers"_s);
        QCOMPARE(capture->demand(), (LoopbackCapture::Demand{30, AudioChannel::Left}));
        QCOMPARE(levels->levels(), QVariantList(32, 0.0));
        levels->setProperty("stereo", true);
        QTest::qWait(5);
        QCOMPARE(capture->demand().channels, AudioChannel::Left | AudioChannel::Right);
        levels.reset();
        QCOMPARE(capture->demand().channels, Channels());
    }

    void soundRaisesTheBandsAndSilenceLowersThem()
    {
        AudioLevels levels;
        levels.setProperty("idleAfter", 100);
        QTest::qWait(5);
        const auto capture = sharedFor<AudioCapture>(u"auto"_s);
        QVERIFY(!levels.playing());
        play(*capture);
        QVERIFY(levels.playing());
        QVERIFY(highest(levels) > 0.3 && highest(levels) <= 1);
        capture->setPlaying(false);
        QVERIFY(levels.playing());
        QTRY_VERIFY(!levels.playing());
        QTRY_COMPARE(levels.levels(), QVariantList(24, 0.0));
    }

    void stereoHasTheLowBandsInTheMiddle()
    {
        AudioLevels normal, reversed, mono, high;
        for (AudioLevels *stereo : {&normal, &reversed}) {
            stereo->setProperty("bands", 25);
            stereo->setProperty("stereo", true);
        }
        reversed.setProperty("reverse", true);
        high.setProperty("reverse", true);
        QTest::qWait(5);
        const auto capture = sharedFor<AudioCapture>(u"auto"_s);
        QCOMPARE(capture->demand(),
                 (LoopbackCapture::Demand{60, AudioChannel::Left | AudioChannel::Right | AudioChannel::Average}));
        // Only the left channel has sound
        play(*capture, {{AudioChannel::Left, m_tone}, {AudioChannel::Average, m_tone}});
        const QVariantList levels = normal.levels();
        QCOMPARE(levels.size(), 25);
        // 13 levels for the left channel and 12 for the right one
        QCOMPARE(levels.last(12), QVariantList(12, 0.0));
        QVariantList left = levels.first(13);
        std::ranges::reverse(left);
        compare(reversed.levels().first(13), left);
        QVariantList flipped = high.levels();
        std::ranges::reverse(flipped);
        compare(mono.levels(), flipped);
    }

    void offScreenItOnlyTellsWhetherItPlays()
    {
        AudioLevels levels;
        levels.setProperty("bands", 8);
        QTest::qWait(5);
        const auto capture = sharedFor<AudioCapture>(u"auto"_s);
        play(*capture);
        levels.setProperty("running", false);
        QCOMPARE(capture->demand().channels, Channels());
        QCOMPARE(levels.levels(), QVariantList(8, 0.0));
        play(*capture);
        QCOMPARE(levels.levels(), QVariantList(8, 0.0));
        QVERIFY(levels.playing());
        levels.setProperty("running", true);
        play(*capture);
        QVERIFY(highest(levels) > 0.3);
    }

private:
    QList<double> after(int frames, SpectrumBands &bands) const
    {
        QList<double> levels;
        for (int i = 0; i < frames; ++i)
            levels = bands.next(m_tone, 1.0 / 60);
        return levels;
    }
    static void compare(const QList<double> &actual, const QList<double> &expected, double tolerance = 1e-6)
    {
        QCOMPARE(actual.size(), expected.size());
        for (qsizetype i = 0; i < actual.size(); ++i)
            QVERIFY2(std::abs(actual[i] - expected[i]) < tolerance,
                     qPrintable(u"%1: %2, not %3"_s.arg(i).arg(actual[i]).arg(expected[i])));
    }
    // Compares two visualizers. Their frames aren't captured at exactly the same time.
    static void compare(const QVariantList &actual, const QVariantList &expected)
    {
        QList<double> first, second;
        for (const QVariant &value : actual)
            first.append(value.toDouble());
        for (const QVariant &value : expected)
            second.append(value.toDouble());
        compare(first, second, 0.05);
    }
    static double highest(const AudioLevels &levels)
    {
        double highest = 0;
        for (const QVariant &level : levels.levels())
            highest = std::max(highest, level.toDouble());
        return highest;
    }
    void play(AudioCapture &capture) const { play(capture, {{AudioChannel::Average, m_tone}}); }
    static void play(AudioCapture &capture, const AudioSpectra &spectra)
    {
        capture.setPlaying(true);
        for (int i = 0; i < 20; ++i) {
            capture.show(spectra);
            QTest::qWait(17);
        }
    }

    Spectrum::Magnitudes m_tone{};
};

YASB_TEST(TestAudioVisualizer)
#include "tst_audio_visualizer.moc"
