#include "services/energy_saver/energy_saver.h"
#include "support/testing.h"

class TestEnergySaver : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void energySaverOverridesWindowsOnlyWhenNeeded_data()
    {
        using enum EnergySaver::Override;
        QTest::addColumn<bool>("on");
        QTest::addColumn<bool>("onBattery");
        QTest::addColumn<int>("charge");
        QTest::addColumn<EnergySaver::Override>("asked");
        QTest::newRow("on") << true << true << 60 << On;
        QTest::newRow("on, plugged in") << true << false << 60 << On;
        QTest::newRow("off") << false << true << 60 << Automatic;
        QTest::newRow("off, plugged in") << false << false << 10 << Automatic;
        QTest::newRow("off where Windows has it on") << false << true << 20 << Off;
        QTest::newRow("on where Windows has it on") << true << true << 10 << Automatic;
        QTest::newRow("no battery") << false << false << 255 << Automatic;
    }
    void energySaverOverridesWindowsOnlyWhenNeeded()
    {
        QFETCH(bool, on);
        QFETCH(bool, onBattery);
        QFETCH(int, charge);
        QTEST(EnergySaver::overrideFor(on, onBattery, charge, 20), "asked");
    }
};

YASB_TEST(TestEnergySaver)
#include "tst_energy_saver.moc"
