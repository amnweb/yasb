#include "services/power_menu/power_session.h"
#include "support/testing.h"

class TestPowerMenu : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void thePowerMenuKnowsItsCommands()
    {
        QCOMPARE(PowerSession::shutdownArguments(u"restart"_s), QStringList({u"/r"_s, u"/t"_s, u"0"_s}));
        QCOMPARE(PowerSession::shutdownArguments(u"force_shutdown"_s),
                 QStringList({u"/s"_s, u"/f"_s, u"/t"_s, u"0"_s}));
        QVERIFY(PowerSession::shutdownArguments(u"lock"_s).isEmpty());
        testkit::expectLog(QtWarningMsg, u"unknown action 'explode'"_s);
        PowerSession session;
        session.run(u"explode"_s);
        QCOMPARE(session.uptime(), 0);
        session.refresh();
        QVERIFY(session.uptime() > 0);
    }
};

YASB_TEST(TestPowerMenu)
#include "tst_power_menu.moc"
