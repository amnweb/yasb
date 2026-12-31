#include "services/window_switcher/window_list.h"
#include "services/windows/window_tracker.h"
#include "support/testing.h"

class TestWindowSwitcher : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void aWindowThatClosedIsGone()
    {
        WindowTracker tracker;
        WindowList list;
        QSignalSpy changed(&list, &WindowList::windowsChanged);
        OpenWindow window;
        window.handle = OpenWindow::handleOf(0x7FFFFFF0);
        window.appId = u"path:C:\\a.exe"_s;
        window.title = u"One"_s;
        window.program = u"C:\\a.exe"_s;
        tracker.put(window);
        QCOMPARE(list.windows().size(), 1);
        const QVariantMap shown = list.windows().first().toMap();
        QCOMPARE(shown[u"hwnd"_s].toInt(), 0x7FFFFFF0);
        QCOMPARE(shown[u"process"_s].toString(), u"a.exe"_s);
        QCOMPARE(shown.size(), 11);
        QVERIFY(!shown.contains(u"monitor"_s));
        // Invalid window handles are ignored
        list.switchTo(0x7FFFFFF0);
        list.close(0x7FFFFFF0);
        QVERIFY(!list.inFront(0x7FFFFFF0));
        tracker.remove(window.handle);
        QCOMPARE(list.windows().size(), 0);
        QCOMPARE(changed.size(), 2);
    }
};

YASB_TEST(TestWindowSwitcher)
#include "tst_window_switcher.moc"
