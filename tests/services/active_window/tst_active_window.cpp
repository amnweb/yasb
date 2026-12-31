#include "services/active_window/active_window_tracker.h"
#include "support/testing.h"

class TestActiveWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void rulesRunOneAfterTheOther()
    {
        const auto rule = [](const QString &pattern, const QString &replacement, const QString &style) {
            return QVariantMap{{u"pattern"_s, pattern}, {u"replacement"_s, replacement}, {u"case"_s, style}};
        };
        const QVariantList rules{rule(u"^(.+) - Firefox$"_s, u"\\1"_s, u"upper"_s),
                                 rule(u"^NEWS$"_s, u"daily news"_s, u"title"_s),
                                 rule(u"no match"_s, u"x"_s, u"lower"_s), rule(u"Daily"_s, {}, {})};
        QCOMPARE(ActiveWindowTracker::rewritten(u"news - Firefox"_s, rules), u"Daily News"_s);
        QCOMPARE(ActiveWindowTracker::rewritten(u"Other"_s, rules), u"Other"_s);
    }

    void withoutAWindowItsLabelShows()
    {
        ActiveWindowTracker tracker;
        QSignalSpy changed(&tracker, &ActiveWindowTracker::windowChanged);
        QVERIFY(tracker.setProperty("noWindowLabel", u"Desktop"_s));
        QCOMPARE(tracker.text(), u"Desktop"_s);
        QVERIFY(!tracker.hasWindow() && tracker.window().isEmpty() && tracker.icon().isEmpty());
        tracker.toggleLabel();
        QCOMPARE(tracker.property("showAlternate").toBool(), true);
        QCOMPARE(changed.size(), 2);
    }
};

YASB_TEST(TestActiveWindow)
#include "tst_active_window.moc"
