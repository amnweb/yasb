#include "services/battery/battery.h"
#include "services/battery/battery_records.h"
#include "support/testing.h"

class TestBattery : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theBatterySaysHowLongItLasts_data()
    {
        QTest::addColumn<QString>("words");
        QTest::newRow("0") << u"a moment"_s;
        QTest::newRow("1") << u"a second"_s;
        QTest::newRow("45") << u"45 seconds"_s;
        QTest::newRow("60") << u"a minute"_s;
        QTest::newRow("150") << u"3 minutes"_s;
        QTest::newRow("3540") << u"59 minutes"_s;
        QTest::newRow("3590") << u"an hour"_s;
        QTest::newRow("7200") << u"2 hours"_s;
        QTest::newRow("9100") << u"3 hours"_s;
        QTest::newRow("86000") << u"a day"_s;
        QTest::newRow("200000") << u"2 days"_s;
    }
    void theBatterySaysHowLongItLasts()
    {
        QTEST(BatteryMonitor::inWords(QByteArray(QTest::currentDataTag()).toInt()), "words");
    }

    void theBatteryGivesNullForWhatItDoesntReport()
    {
        QVariantMap data = BatteryMonitor::toMap(
            {.charge = 80, .timeRemaining = 3725, .rate = -12.5, .fullCapacity = 45000, .designedCapacity = 50000});
        QCOMPARE(data[u"timeText"_s], QVariant(u"1:02:05"_s));
        QCOMPARE(data[u"health"_s], QVariant(90.0));
        QCOMPARE(data[u"rate"_s], QVariant(-12.5));
        QCOMPARE(data[u"voltage"_s], QVariant::fromValue(nullptr));
        QCOMPARE(data[u"timeUnknown"_s], QVariant(false));
        data = BatteryMonitor::toMap({.charge = 80, .pluggedIn = true});
        QCOMPARE(data[u"timeUnlimited"_s], QVariant(true));
        QCOMPARE(data[u"timeRemaining"_s], QVariant(-2));
        QCOMPARE(data[u"timeText"_s], QVariant(QString()));
    }

    void levelsTellTheChargeAndWhatThePcDid()
    {
        constexpr quint64 NOON = 134'108'640'000'000'000, MINUTE = 60 * 10'000'000;
        const QList<battery::ChargeRecord> records{
            {NOON + 101 * MINUTE, 0x200, 60000, 50000}, // Above 100%
            {NOON + 99 * MINUTE, 0x200, 40000, 50000},  // Wakes up and starts again
            {NOON + 95 * MINUTE, 0x202, 40000, 50000},  // Goes to sleep
            {NOON + 30 * MINUTE, 0x204, 44000, 50000},  // Runs again, then off for over an hour
            {NOON + 20 * MINUTE, 0x402, 45000, 50000},  // Standby on battery
            {NOON + 10 * MINUTE, 0x201, 49000, 50000},  // Unplugged
            {NOON, 0x101, 50000, 50000},                // Plugged in
        };
        QStringList levels;
        for (const QVariant &level : battery::toLevels(records)) {
            const QVariantMap map = level.toMap();
            levels.append(u"%1 %2 %3"_s.arg(map[u"percent"_s].toInt())
                              .arg(int(map[u"pluggedIn"_s].toBool()))
                              .arg(map[u"state"_s].toString()));
        }
        QCOMPARE(levels, QStringList({u"100 1 active"_s, u"98 0 active"_s, u"90 0 standby"_s, u"88 0 off"_s,
                                      u"80 0 off"_s, u"80 0 off"_s, u"100 0 active"_s}));
    }
};

YASB_TEST(TestBattery)
#include "tst_battery.moc"
