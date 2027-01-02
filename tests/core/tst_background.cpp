#include "core/background.h"
#include "support/testing.h"

#include <QThread>

class TestBackground : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void backgroundWorkIsDroppedWithItsOwner()
    {
        bool done = false;
        auto owner = std::make_unique<QObject>();
        background::run(owner.get(), [] { return 1; }, [&](int, const QString &) { done = true; }, u"No"_s);
        owner.reset();
        QTest::qWait(50);
        QVERIFY(!done);

        QObject other;
        QString failure, thrown;
        background::run(
            &other, []() -> int { throw background::Failure{u"In words"_s}; },
            [&](int, const QString &error) { failure = error; }, u"No"_s);
        testkit::expectLog(QtWarningMsg, u"No - .*deep"_s);
        background::run(
            &other, []() -> int { throw std::runtime_error("deep"); },
            [&](int, const QString &error) { thrown = error; }, u"No"_s);
        QTRY_COMPARE(failure, u"In words"_s);
        QTRY_COMPARE(thrown, u"No"_s);
    }

    void aWorkerDoesWhatIsLeftInOrderAndEnds()
    {
        QStringList done;
        auto held = std::make_shared<int>(1);
        const std::weak_ptr<int> holding = held;
        {
            background::Worker worker;
            testkit::expectLog(QtWarningMsg, u"Work in the background failed - .*deep"_s);
            worker.submit([] { throw std::runtime_error("deep"); });
            for (int number = 0; number < 5; ++number) {
                worker.submit([&done, number, held] {
                    QThread::msleep(2);
                    background::post([&done, number] { done.append(QString::number(number)); });
                });
            }
            held.reset();
        }
        QTRY_COMPARE(done.join(u' '), u"0 1 2 3 4"_s);
        QTRY_VERIFY(holding.expired());
    }
};

YASB_TEST(TestBackground)
#include "tst_background.moc"
