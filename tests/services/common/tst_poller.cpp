#include "services/common/poller.h"
#include "support/testing.h"

#include <atomic>

class TestPoller : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void aPollerServesEveryUserAndStopsWithTheLast()
    {
        std::atomic<int> readers = 0, reads = 0;
        Poller<int> poller([&] {
            ++readers;
            const auto closed = std::shared_ptr<void>(nullptr, [&](void *) { --readers; });
            return [&reads, closed] { return ++reads; };
        });
        QList<int> first, second;
        auto one = std::make_unique<QObject>(), two = std::make_unique<QObject>();
        poller.join(one.get(), 60'000, [&](int value) { first.append(value); });
        QTRY_COMPARE(first, QList<int>{1});
        // The last value is delivered immediately, without reading it again
        poller.join(two.get(), 60'000, [&](int value) { second.append(value); });
        QCOMPARE(second, QList<int>{1});
        QTest::qWait(50);
        QCOMPARE(int(reads), 1);

        // The shortest interval is used
        poller.setInterval(two.get(), 20);
        QTRY_VERIFY(first.size() >= 4);
        QCOMPARE(second.last(), first.last());
        two.reset();
        const int before = reads;
        QTest::qWait(100);
        // Another read may have been about to start
        QCOMPARE_LE(int(reads), before + 1);

        const int last = reads;
        poller.readNow();
        QTRY_VERIFY(first.last() > last);
        one.reset();
        QTRY_COMPARE(int(readers), 0);

        // It starts from the beginning without the old value
        QObject three;
        QList<int> third;
        poller.join(&three, 60'000, [&](int value) { third.append(value); });
        QVERIFY(third.isEmpty());
        QTRY_COMPARE(third, QList<int>{before + 2});
    }
};

YASB_TEST(TestPoller)
#include "tst_poller.moc"
