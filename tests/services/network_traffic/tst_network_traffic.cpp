#include "services/network_traffic/network_traffic.h"
#include "support/testing.h"

namespace {

win::NetworkAdapter adapter(quint64 uploaded, quint64 downloaded)
{
    return {.uploaded = uploaded, .downloaded = downloaded, .connected = true};
}

} // namespace

class TestNetworkTraffic : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void ratesAndSessionsStartAgainWithAnotherNetworkOrAReset()
    {
        const ConnectionKey home{u"wired"_s, u"Home"_s}, office{u"wireless"_s, u"Office"_s};
        TrafficSession session;
        session.sample(home, adapter(1000, 2000), 1, false);
        auto totals = session.sample(home, adapter(1400, 2600), 3, false);
        QCOMPARE(totals.uploadRate, 200);
        QCOMPARE(totals.downloadRate, 300);
        QCOMPARE(totals.uploaded, 400);
        QCOMPARE(totals.downloaded, 600);
        QCOMPARE(totals.seconds, 2);
        // The adapter was restarted
        totals = session.sample(home, adapter(10, 10), 4, false);
        QCOMPARE(totals.uploaded, 400);
        QCOMPARE(totals.uploadRate, 0);
        // There is no rate after a pause
        session.pause();
        totals = session.sample(home, adapter(9000, 9000), 9, false);
        QCOMPARE(totals.uploadRate, 0);
        QCOMPARE(totals.uploaded, 400);

        totals = session.sample(office, adapter(90000, 90000), 10, false);
        QCOMPARE(totals.uploaded, 0);
        QCOMPARE(session.sample(office, adapter(90100, 90200), 11, false).downloaded, 200);
        totals = session.sample(office, adapter(90200, 90400), 12, true);
        QCOMPARE(totals.downloaded, 0);
        QCOMPARE(totals.seconds, 0);
    }

    void theHistoryKeepsLocalMidnightsAcrossAClockChange()
    {
        const QTimeZone zone("Europe/Belgrade");
        const auto queries = dailyQueries(QDate(2026, 11, 5), zone);
        QList<QDateTime> days;
        bool longDay = false;
        for (const UsageQuery &query : queries) {
            for (QDateTime day = query.start; day < query.end; day = day.addSecs(24 * 3600)) {
                days.append(day.toTimeZone(zone));
                if (query.step == UsageQuery::Total) {
                    longDay = query.start.secsTo(query.end) == 25 * 3600;
                    break;
                }
            }
        }
        QCOMPARE(days.size(), 29);
        QVERIFY(longDay);
        for (int day = 0; day < 29; ++day) {
            QCOMPARE(days[day].time(), QTime(0, 0));
            QCOMPARE(days[day].date(), QDate(2026, 11, 5).addDays(day - 29));
        }
        // A single query if every day has 24 hours
        QCOMPARE(dailyQueries(QDate(2026, 12, 30), zone).size(), 1);
    }

    void widgetsOfTheSameAdapterShareASampler()
    {
        TrafficSampler &ethernet = TrafficSampler::instance(u"Ethernet"_s);
        QCOMPARE(&TrafficSampler::instance(u"ethernet"_s), &ethernet);
        QVERIFY(&TrafficSampler::instance(u"auto"_s) != &ethernet);
    }

private:
    testkit::Home m_home;
};

YASB_TEST(TestNetworkTraffic)
#include "tst_network_traffic.moc"
