#include "services/clock/alarm_clock.h"
#include "services/clock/alarms.h"
#include "services/clock/cities.h"
#include "services/clock/time_zones.h"
#include "support/testing.h"

namespace {

const QList<int> EVERY_DAY{0, 1, 2, 3, 4, 5, 6};
constexpr double HOUR = 3600, DAY = 24 * HOUR;
const QString DEFAULT_SOUND, STOPPED = u"stopped"_s;

double at(int hour, int minute, int second)
{
    // A Wednesday
    return double(QDateTime(QDate(2026, 12, 16), QTime(hour, minute, second)).toSecsSinceEpoch());
}

} // namespace

class TestClock : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        QFile::remove(paths::appData(u"services/clock/alarms.json"_s));
        QFile::remove(paths::appData(u"services/clock/cities.json"_s));
        restart();
    }

    void anAlarmRingsOnlyAtItsTime_data()
    {
        QTest::addColumn<int>("minute");
        QTest::addColumn<QList<int>>("days");
        QTest::addColumn<double>("since");
        QTest::addColumn<bool>("rings");
        QTest::addColumn<bool>("staysOn");
        QTest::newRow("once") << 30 << QList<int>() << 8 * HOUR << true << false;
        QTest::newRow("daily after days asleep") << 30 << EVERY_DAY << 3 * DAY << true << true;
        QTest::newRow("other weekday") << 30 << QList<int>{3} << 8 * HOUR << false << true;
        QTest::newRow("not yet") << 31 << QList<int>() << 8 * HOUR << false << true;
        QTest::newRow("set this minute") << 30 << QList<int>() << 0.0 << false << true;
        QTest::newRow("late once") << 25 << QList<int>() << 8 * HOUR << false << false;
        QTest::newRow("late daily") << 25 << EVERY_DAY << 8 * HOUR << false << true;
    }
    void anAlarmRingsOnlyAtItsTime()
    {
        QFETCH(int, minute);
        QFETCH(QList<int>, days);
        QFETCH(double, since);
        AlarmClock clock;
        m_now -= since;
        AlarmService::instance().saveAlarm({.hour = 7, .minute = minute, .days = days, .name = u"Gym"_s});
        m_now += since;
        AlarmService::instance().check();
        QTEST(!clock.ringing().toMap().isEmpty(), "rings");
        QTEST(clock.alarms().first().toMap().value(u"on"_s).toBool(), "staysOn");
    }

    void aSnoozedAlarmRingsAgain()
    {
        AlarmClock clock;
        ring();
        QCOMPARE(ringing(clock), u"Gym"_s);
        clock.snooze(5);
        QCOMPARE(ringing(clock), QString());
        QCOMPARE(clock.ringing(), QVariant::fromValue(nullptr));
        m_now += 5 * 60;
        AlarmService::instance().check();
        QCOMPARE(ringing(clock), u"Gym"_s);
    }

    void turningOffOrDeletingAnAlarmStopsIt()
    {
        AlarmClock clock;
        ring();
        clock.turnAlarm(1, false);
        QCOMPARE(ringing(clock), QString());
        QCOMPARE(m_sounds, QStringList({DEFAULT_SOUND, STOPPED}));
        clock.turnAlarm(1, true);
        m_now += DAY;
        AlarmService::instance().check();
        QCOMPARE(ringing(clock), u"Gym"_s);
        clock.removeAlarm(1);
        QCOMPARE(ringing(clock), QString());
        QVERIFY(clock.alarms().isEmpty());
    }

    void aPausedTimerKeepsItsTimeAndRingsAtItsEnd()
    {
        AlarmClock clock;
        clock.runTimer(300, u"Tea"_s);
        m_now += 100;
        clock.pauseTimer(1);
        QCOMPARE(clock.timers().first().toMap().value(u"paused"_s).toInt(), 200);
        m_now += HOUR;
        clock.resumeTimer(1);
        m_now += 199;
        AlarmService::instance().check();
        QCOMPARE(ringing(clock), QString());
        m_now += 1;
        AlarmService::instance().check();
        QCOMPARE(ringing(clock), u"Tea"_s);
        QVERIFY(clock.timers().isEmpty());
    }

    void theSoundRepeatsUntilItIsStopped()
    {
        AlarmClock clock;
        clock.setSoundInterval(500);
        clock.runTimer(60, u"Egg"_s);
        m_now += 60;
        AlarmService::instance().check();
        QTRY_COMPARE(m_sounds, QStringList({DEFAULT_SOUND, DEFAULT_SOUND}));
        clock.stop();
        QTest::qWait(600);
        QCOMPARE(m_sounds, QStringList({DEFAULT_SOUND, DEFAULT_SOUND, STOPPED}));
    }

    void aSoundThatIsGoneGivesTheUsualOne()
    {
        AlarmClock clock;
        clock.setSoundFile(u"gone.wav"_s);
        AlarmService::instance().playSound = [this](const QString &file) {
            m_sounds.append(file);
            return file.isEmpty();
        };
        clock.runTimer(1, {});
        m_now += 1;
        AlarmService::instance().check();
        QCOMPARE(m_sounds, QStringList({u"gone.wav"_s, DEFAULT_SOUND}));
    }

    void alarmsTimersAndWhatRingsAreSaved()
    {
        QVariantList alarms, timers;
        QVariant ringing;
        {
            AlarmClock clock;
            ring();
            clock.saveAlarm(0, 22, 0, {4, 0}, u"Backup"_s);
            clock.runTimer(60, u"Egg"_s);
            alarms = clock.alarms();
            timers = clock.timers();
            ringing = clock.ringing();
            QCOMPARE(alarms.size(), 2);
        }
        // This is the format of files that users already have
        const QJsonObject saved =
            QJsonDocument::fromJson(testkit::read(paths::appData(u"services/clock/alarms.json"_s))).object();
        QCOMPARE(saved[u"alarms"][0].toObject().keys(),
                 QStringList(
                     {u"after"_s, u"days"_s, u"hour"_s, u"id"_s, u"minute"_s, u"name"_s, u"on"_s, u"snoozed_until"_s}));
        QCOMPARE(saved[u"timers"][0].toObject().keys(),
                 QStringList({u"duration"_s, u"ends_at"_s, u"id"_s, u"name"_s, u"paused"_s}));
        QCOMPARE(saved[u"ringing"][0].toObject().keys(),
                 QStringList({u"at"_s, u"duration"_s, u"id"_s, u"kind"_s, u"name"_s, u"sound_until"_s}));
        restart();
        AlarmClock clock;
        AlarmService::instance().check();
        QCOMPARE(clock.alarms(), alarms);
        QCOMPARE(clock.timers(), timers);
        QCOMPARE(clock.ringing(), ringing);
    }

    void onlyOneClockShowsWhatRings()
    {
        auto first = std::make_unique<AlarmClock>();
        AlarmClock second;
        second.runTimer(60, u"Tea"_s);
        m_now += 60;
        AlarmService::instance().check();
        QCOMPARE(ringing(*first), u"Tea"_s);
        QCOMPARE(ringing(second), QString());
        first.reset();
        QCOMPARE(ringing(second), u"Tea"_s);
    }

    void aBrokenFileIsLogged()
    {
        testkit::write(paths::appData(u"services/clock/alarms.json"_s), "[");
        delete &AlarmService::instance();
        testkit::expectLog(QtWarningMsg, u"Could not read .*alarms\\.json"_s);
        QVERIFY(AlarmService::instance().alarms().isEmpty());
        testkit::write(paths::appData(u"services/clock/cities.json"_s), "[]");
        delete &SavedCities::instance();
        testkit::expectLog(QtWarningMsg, u"Could not read .*cities\\.json"_s);
        QVERIFY(SavedCities::instance().names().isEmpty());
    }

    void citiesAreSaved()
    {
        {
            TimeZones zones;
            for (const QString &name : {u"Tokyo"_s, u"São Paulo"_s, u"Tokyo"_s, u"Atlantis"_s})
                zones.addCity(name);
            zones.showCity(u"São Paulo"_s);
        }
        restart();
        TimeZones zones;
        QCOMPARE(names(zones.cities()), QStringList({u"Tokyo"_s, u"São Paulo"_s}));
        QCOMPARE(zones.shownCity(), u"São Paulo"_s);
        zones.removeCity(u"São Paulo"_s);
        QCOMPARE(zones.shownCity(), QString());
    }

    void aCityIsFoundByItsName_data()
    {
        QTest::addColumn<QStringList>("found");
        QTest::newRow("san") << QStringList{u"San Francisco"_s, u"San Juan"_s, u"Santiago"_s, u"Busan"_s};
        QTest::newRow("Zürich") << QStringList{u"Zurich"_s, u"Geneva"_s};
    }
    void aCityIsFoundByItsName()
    {
        QTEST(names(TimeZones().findCities(QString::fromUtf8(QTest::currentDataTag()))), "found");
    }

    void everyCityHasAZoneOfWindows()
    {
        for (const City &city : cities())
            QVERIFY2(QTimeZone(city.zone.toUtf8()).isValid(), qPrintable(city.zone));
    }

    void anUnknownTimeZoneShowsLocalTime()
    {
        const QString pattern = u"yyyy-MM-dd HH t"_s;
        testkit::expectLog(QtWarningMsg, u"Unknown time zone 'Mars/Olympus'"_s);
        QCOMPARE(TimeZones().format(u"Mars/Olympus"_s, pattern, {}),
                 QLocale().toString(QDateTime::currentDateTime(), pattern));
        // The error is only logged once
        QTest::failOnWarning();
        TimeZones().format(u"Mars/Olympus"_s, pattern, {});
        QCOMPARE(TimeZones().format({}, u"MMMM"_s, u"de_DE"_s),
                 QLocale(u"de_DE"_s).toString(QDateTime::currentDateTime(), u"MMMM"_s));
    }

private:
    void restart()
    {
        delete &SavedCities::instance();
        delete &AlarmService::instance();
        m_now = at(7, 30, 5);
        m_sounds.clear();
        AlarmService &service = AlarmService::instance();
        service.now = [this] { return m_now; };
        service.playSound = [this](const QString &file) {
            m_sounds.append(file);
            return true;
        };
        service.stopSound = [this] { m_sounds.append(STOPPED); };
    }

    // An alarm for every day at 7:30, which is the current time
    void ring()
    {
        m_now -= 8 * HOUR;
        AlarmService::instance().saveAlarm({.hour = 7, .minute = 30, .days = EVERY_DAY, .name = u"Gym"_s});
        m_now += 8 * HOUR;
        AlarmService::instance().check();
    }

    static QString ringing(const AlarmClock &clock) { return clock.ringing().toMap().value(u"name"_s).toString(); }

    static QStringList names(const QVariantList &rows)
    {
        QStringList names;
        for (const QVariant &row : rows)
            names.append(row.toMap().value(u"name"_s).toString());
        return names;
    }

    testkit::Home m_home;
    double m_now = 0;
    QStringList m_sounds;
};

YASB_TEST(TestClock)
#include "tst_clock.moc"
