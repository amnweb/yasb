#include "services/media/media_app.h"
#include "services/media/media_art.h"
#include "services/media/media_service.h"
#include "services/media/now_playing.h"
#include "support/testing.h"

#include <QBuffer>

namespace {

// Replaces the media sessions of Windows
class FakeSessions : public MediaSessions
{
public:
    explicit FakeSessions(QStringList &asked)
        : m_asked(asked)
    {
    }

    void send(const QString &id, Command command) override { m_asked.append(u"%1 %2"_s.arg(id).arg(command)); }
    void setShuffle(const QString &id, bool shuffle) override
    {
        m_asked.append(u"%1 shuffle %2"_s.arg(id).arg(shuffle));
    }
    void setRepeat(const QString &id, const QString &repeat) override { m_asked.append(id + u" repeat "_s + repeat); }
    void seek(const QString &id, double seconds) override { m_asked.append(u"%1 seek %2"_s.arg(id).arg(seconds)); }

private:
    QStringList &m_asked;
};

QByteArray png(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray file;
    QBuffer buffer(&file);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return file;
}

QList<MediaApp> apps(const QStringList &ids)
{
    QList<MediaApp> apps;
    for (const QString &id : ids)
        apps.append({id, id.toUpper(), id + u".exe"_s});
    return apps;
}

} // namespace

class TestMedia : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_asked.clear();
        // The first object is used as the shared instance
        m_service.reset();
        auto sessions = std::make_unique<FakeSessions>(m_asked);
        m_sessions = sessions.get();
        m_service = std::make_unique<MediaService>(std::move(sessions));
    }

    void thePositionMovesOnlyWhilePlayingAndStopsAtTheEnd()
    {
        MediaPlayer player{
            .playback = {.playing = true, .rate = 2}, .position = 10, .positionTime = 995, .duration = 100};
        QCOMPARE(player.positionAt(1000), 20.0);
        player.duration = 15;
        QCOMPARE(player.positionAt(1000), 15.0);
        player.playback.playing = false;
        QCOMPARE(player.positionAt(1000), 10.0);
        player.playback.playing = true;
        player.positionTime = 0;
        QCOMPARE(player.positionAt(1000), 10.0);
    }

    void anOlderOrUnsetPositionIsIgnored()
    {
        MediaPlayer player;
        player.apply(MediaTimeline{30, 2000, 100});
        player.apply(MediaTimeline{10, 1500, 100});
        // The empty time of Windows in the year 1601
        player.apply(MediaTimeline{50, -11'644'473'600, 500});
        QCOMPARE(player.position, 30.0);
        QCOMPARE(player.positionTime, 2000.0);
        QCOMPARE(player.duration, 100.0);
    }

    void pausingKeepsThePositionItReached()
    {
        MediaPlayer player{.playback = {.playing = true}, .position = 10, .positionTime = 1000, .duration = 100};
        player.apply(MediaPlayback{.canShuffle = true, .repeat = u"list"_s}, 1010);
        QCOMPARE(player.position, 20.0);
        QCOMPARE(player.positionTime, 1010.0);
        QVERIFY(!player.playback.playing && player.playback.canShuffle);
        // A player that is already playing at the start. Chrome reports the time when the playback was started.
        MediaPlayer chrome;
        chrome.apply(MediaPlayback{.playing = true}, 1065);
        chrome.apply(MediaTimeline{0, 1000, 600});
        QCOMPARE(chrome.positionAt(1065), 65.0);
    }

    void itFollowsWindowsUntilOneIsPicked()
    {
        NowPlaying shown;
        QVERIFY(!shown.available() && !shown.canNext());
        emit m_sessions->appsChanged(apps({u"a"_s, u"b"_s, u"c"_s}), u"b"_s, true);
        QCOMPARE(shown.appName(), u"B"_s);
        QCOMPARE(shown.sessionCount(), 3);
        shown.switchSession(1);
        QCOMPARE(shown.appId(), u"c"_s);
        // The player stays selected when other players are opened or closed
        emit m_sessions->appsChanged(apps({u"a"_s, u"b"_s, u"c"_s, u"d"_s}), u"a"_s, false);
        QCOMPARE(shown.appId(), u"c"_s);
        emit m_sessions->appsChanged(apps({u"a"_s, u"b"_s, u"d"_s}), u"a"_s, false);
        QCOMPARE(shown.appId(), u"a"_s);
        shown.switchSession(-1);
        QCOMPARE(shown.appId(), u"d"_s);
        emit m_sessions->appsChanged({}, QString(), true);
        QVERIFY(!shown.available());
        shown.switchSession(1);
        QCOMPARE(shown.appId(), QString());
    }

    void itShowsWhatPlaysAndTicksWhileItDoes()
    {
        NowPlaying shown;
        shown.setPositionInterval(10);
        QCOMPARE(shown.positionInterval(), 50);
        emit m_sessions->appsChanged(apps({u"spotify"_s}), u"spotify"_s, true);
        emit m_sessions->trackChanged(u"spotify"_s, {u"Song"_s, u"Band"_s, u"Album"_s, png(64, 32)});
        emit m_sessions->playbackChanged(u"spotify"_s, {.playing = true, .canSeek = true});
        QVERIFY(!shown.canSeek());
        emit m_sessions->timelineChanged(u"spotify"_s, {5, MediaService::now(), 200});
        QCOMPARE(shown.title() + shown.artist() + shown.albumTitle(), u"SongBandAlbum"_s);
        QVERIFY(shown.canSeek() && shown.position() >= 5 && shown.position() < 6);
        QSignalSpy ticks(&shown, &NowPlaying::positionChanged);
        QTRY_VERIFY(ticks.size() >= 2);
        emit m_sessions->playbackChanged(u"spotify"_s, {.playing = false});
        ticks.clear();
        QTest::qWait(120);
        QCOMPARE(ticks.size(), 0);

        // The URL only changes with a new cover
        const QString art = shown.thumbnail();
        QVERIFY(art.startsWith(u"image://media-art/"_s));
        emit m_sessions->trackChanged(u"spotify"_s, {u"Other"_s, {}, {}, png(64, 32)});
        QCOMPARE(shown.thumbnail(), art);
        MediaArt provider;
        QSize size;
        const QString id = art.section(u'/', -1);
        QCOMPARE(provider.requestImage(id, &size, QSize(16, 16)).size(), QSize(16, 8));
        QCOMPARE(size, QSize(64, 32));
        emit m_sessions->trackChanged(u"spotify"_s, {u"Other"_s, {}, {}, {}});
        QCOMPARE(shown.thumbnail(), QString());
        QVERIFY(provider.requestImage(id, &size, QSize()).isNull());
    }

    void controlsAskThePlayer()
    {
        NowPlaying shown;
        emit m_sessions->appsChanged(apps({u"a"_s}), u"a"_s, true);
        shown.playPause();
        shown.next();
        // The player doesn't support it
        shown.toggleShuffle();
        shown.cycleRepeat();
        for (const QString &repeat : {u"none"_s, u"list"_s, u"track"_s}) {
            emit m_sessions->playbackChanged(u"a"_s, {.canShuffle = true, .canRepeat = true, .repeat = repeat});
            shown.cycleRepeat();
        }
        shown.toggleShuffle();
        shown.seek(42.5);
        QCOMPARE(m_asked, QStringList({u"a 0"_s, u"a 2"_s, u"a repeat list"_s, u"a repeat track"_s, u"a repeat none"_s,
                                       u"a shuffle 1"_s, u"a seek 42.5"_s}));
        // The position changes after the player has accepted the command
        QCOMPARE(shown.position(), 0.0);
        emit m_sessions->sought(u"a"_s, 42.5);
        QCOMPARE(shown.position(), 42.5);
    }

    void anAppWithoutANameHasOneToRead()
    {
        QCOMPARE(mediaApp(u"no.such-player_app"_s).name, u"such player app"_s);
        QCOMPARE(mediaApp(u"NoSuch.exe"_s).name, u"NoSuch"_s);
        QCOMPARE(mediaApp(u"NoSuch.exe"_s).process, u"NoSuch.exe"_s);
    }

private:
    QStringList m_asked;
    std::unique_ptr<MediaService> m_service;
    FakeSessions *m_sessions = nullptr;
};

YASB_TEST(TestMedia)
#include "tst_media.moc"
