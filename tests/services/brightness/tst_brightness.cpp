#include "services/brightness/display_brightness.h"
#include "services/brightness/display_list.h"
#include "support/testing.h"

class TestBrightness : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void nightCanCrossMidnight()
    {
        const auto isNight = &DisplayBrightness::isBetween;
        QVERIFY(isNight({21, 0}, {20, 0}, {6, 30}));
        QVERIFY(isNight({5, 0}, {20, 0}, {6, 30}));
        QVERIFY(!isNight({12, 0}, {20, 0}, {6, 30}));
        QVERIFY(isNight({13, 0}, {12, 0}, {14, 0}));
        QVERIFY(!isNight({15, 0}, {12, 0}, {14, 0}));
        QVERIFY(!isNight({12, 0}, QTime::fromString(u"nonsense"_s, Qt::ISODate), {14, 0}));
        QVERIFY(QTime::fromString(u"20:00"_s, Qt::ISODate).isValid());
    }

    void theDisplayListChangesValuesInPlace()
    {
        DisplayList list;
        QSignalSpy reset(&list, &DisplayList::modelReset), changed(&list, &DisplayList::dataChanged),
            count(&list, &DisplayList::countChanged);
        Display left{.id = 1, .name = u"Left"_s, .brightness = 40}, right{.id = 2, .name = u"Right"_s};
        list.update({left, right});
        QCOMPARE(list.count(), 2);
        QCOMPARE(reset.size(), 1);
        QCOMPARE(count.size(), 1);
        left.brightness = 50;
        list.update({left, right});
        QCOMPARE(reset.size(), 1);
        QCOMPARE(changed.size(), 1);
        const int brightness = list.roleNames().key("brightness");
        QCOMPARE(list.data(list.index(0), brightness).toInt(), 50);
        QCOMPARE(list.data(list.index(1), brightness).toInt(), -1);
        list.update({left, right});
        QCOMPARE(changed.size(), 1);
        list.update({right});
        QCOMPARE(reset.size(), 2);
    }
};

YASB_TEST(TestBrightness)
#include "tst_brightness.moc"
