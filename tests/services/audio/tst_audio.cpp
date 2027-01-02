#include "services/audio/audio_input.h"
#include "services/audio/audio_output.h"
#include "support/testing.h"

#include <atomic>
#include <mutex>
#include <semaphore>

namespace {

const QVariantList DEVICES{QVariantMap{{u"id"_s, u"a"_s}, {u"name"_s, u"Speakers"_s}, {u"current"_s, true}}};

// A fake device that is used on the audio thread instead of the real one
class FakeDevice : public AudioDevice
{
public:
    // Called by the test

    int requests() const { return m_requests; }
    void change(const std::function<void()> &work)
    {
        const std::lock_guard lock(m_mutex);
        work();
    }
    QStringList chosen()
    {
        const std::lock_guard lock(m_mutex);
        return m_defaults;
    }
    // Blocks the audio thread until resume() is called
    void hang() { m_free.acquire(); }
    void resume() { m_free.release(); }

    AudioEvents events;
    AudioDeviceInfo info{true, u"Speakers"_s, DEVICES};
    AudioLevel level{30, false};
    QList<AudioApp> apps{{1, 10, u"vlc.exe"_s, u"VLC"_s, {}, {80, false}}};

    AudioAnswer answer(const AudioRequest &request) override
    {
        ++m_requests;
        m_free.acquire();
        m_free.release();
        const std::lock_guard lock(m_mutex);
        level = request.change.on(level);
        for (AudioApp &app : apps)
            app.level = request.appChanges.value(app.key).on(app.level);
        if (!request.newDefault.isEmpty())
            m_defaults.append(request.newDefault);
        AudioAnswer answer{.level = level};
        if (request.open)
            answer.device = info;
        if (request.readApps)
            answer.apps = apps;
        return answer;
    }

private:
    std::mutex m_mutex;
    QStringList m_defaults;
    std::binary_semaphore m_free{1};
    std::atomic_int m_requests = 0;
};

struct Audio
{
    Audio()
    {
        if (!QTest::qWaitFor([this] { return endpoint.available(); }))
            qWarning() << "The device was not opened";
    }

    std::shared_ptr<FakeDevice> device = std::make_shared<FakeDevice>();
    AudioEndpoint endpoint{[this](const AudioEvents &events) {
        device->events = events;
        return device;
    }};
};

} // namespace

class TestAudio : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testProgramName()
    {
        QCOMPARE(AudioDevice::nameOfProgram(u"my.media player.exe"_s), u"My Media Player"_s);
        QCOMPARE(AudioDevice::nameOfProgram(u"VLC.EXE"_s), u"Vlc"_s);
    }

    void testDevice()
    {
        Audio audio;
        const AudioOutput output(audio.endpoint);
        QCOMPARE(output.deviceName(), u"Speakers"_s);
        QCOMPARE(output.devices(), DEVICES);
        QCOMPARE(output.volume(), 30);

        audio.device->change([&] {
            audio.device->info = {};
            audio.device->level = {};
        });
        audio.device->events.deviceChanged();
        QTRY_VERIFY(!output.available());
        QCOMPARE(output.volume(), 0);
        audio.endpoint.setDefault(u"b"_s);
        QTRY_COMPARE(audio.device->chosen(), QStringList(u"b"_s));
        QCOMPARE(audio.device->requests(), 3);
    }

    // The GUI thread is never blocked by a hanging device, and the requests are merged. The device only goes on after
    // resume(), so if the GUI thread waited for it, this test would never end.
    void testHangingDevice()
    {
        Audio audio;
        AudioOutput output(audio.endpoint);
        QSignalSpy changed(&output, &AudioOutput::volumeChanged);
        audio.device->hang();
        for (int volume = 1; volume <= 100; ++volume) {
            output.setVolume(volume);
            output.refreshApps();
            audio.device->events.levelChanged();
            audio.device->events.deviceChanged();
        }
        output.toggleMute();
        // Wait until the delayed reopening of the device is due
        QTest::qWait(100);
        QCOMPARE(output.volume(), 100);
        QVERIFY(output.muted());
        QCOMPARE(output.deviceName(), u"Speakers"_s);
        QCOMPARE(changed.count(), 101);

        audio.device->resume();
        QTRY_COMPARE(output.apps().size(), 1);
        // The first request, the one that hung, one with all merged changes, and another one if the device was reopened
        // later than that
        QCOMPARE_LE(audio.device->requests(), 4);
        QCOMPARE(audio.device->level, (AudioLevel{100, true}));
        QCOMPARE(output.volume(), 100);
    }

    // The endpoint can be destroyed while the device hangs
    void testHangingWhileClosing()
    {
        auto audio = std::make_unique<Audio>();
        const auto device = audio->device;
        device->hang();
        audio->endpoint.setVolume(50);
        // This would never end if it waited for the device
        audio.reset();
        device->resume();
        // The worker thread has released the device
        QTRY_COMPARE(device.use_count(), 1L);
    }

    void testLevelFromWindows()
    {
        Audio audio;
        const AudioOutput output(audio.endpoint);
        audio.device->change([&] { audio.device->level = {70, true}; });
        audio.device->events.levelChanged();
        QTRY_COMPARE(output.volume(), 70);
        QVERIFY(output.muted());
    }

    // An outdated answer must not reset a slider the user is dragging
    void testOldAnswer()
    {
        Audio audio;
        AudioOutput output(audio.endpoint);
        QList<int> volumes;
        connect(&output, &AudioOutput::volumeChanged, this, [&] { volumes.append(output.volume()); });
        audio.device->hang();
        output.setVolume(40);
        output.setVolume(50);
        audio.device->resume();
        QTRY_COMPARE(audio.device->requests(), 3);
        QTest::qWait(20);
        QCOMPARE(volumes, QList({40, 50}));
    }

    void testApps()
    {
        Audio audio;
        AudioOutput output(audio.endpoint), other(audio.endpoint);
        QSignalSpy changed(&output, &AudioOutput::appsChanged);
        QVERIFY(output.apps().isEmpty());
        output.refreshApps();
        QVERIFY(changed.wait(testkit::LONGEST_WAIT));
        const auto app = [&] { return output.apps().value(0).toMap(); };
        QCOMPARE(app()[u"name"_s], u"VLC"_s);
        QCOMPARE(app()[u"volume"_s], 80);
        QCOMPARE(other.apps(), output.apps());

        output.setAppVolume(1, 200);
        QCOMPARE(app()[u"volume"_s], 100);
        QCOMPARE(changed.count(), 1);
        output.setAppMuted(1, true);
        QVERIFY(app()[u"muted"_s].toBool());
        QCOMPARE(changed.count(), 2);
        // There is no app with this key
        output.setAppVolume(9, 50);
        output.refreshApps();
        QVERIFY(changed.wait(testkit::LONGEST_WAIT));
        QCOMPARE(audio.device->apps[0].level, (AudioLevel{100, true}));
    }

    void testMicrophoneMutesAtZero()
    {
        Audio audio;
        AudioInput input(audio.endpoint);
        input.setVolume(0);
        QVERIFY(input.muted());
        input.setVolume(20);
        QVERIFY(!input.muted());
        QTRY_COMPARE(audio.device->level, (AudioLevel{20, false}));
    }
};

YASB_TEST(TestAudio)
#include "tst_audio.moc"
