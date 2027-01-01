#include "support/testing.h"

#include "bar/bar_manager.h"
#include "bar/bar_window.h"
#include "services/audio_visualizer/audio_capture.h"
#include "services/systray/tray_icons.h"
#include "services/updates/update_tools.h"
#include "services/windows/window_tracker.h"

#include <QQuickItem>

namespace {

const QStringList WIDGETS{
    u"ActiveWindow"_s,
    u"AudioVisualizer"_s,
    u"Battery"_s,
    u"Bin"_s,
    u"Bluetooth"_s,
    u"Brightness"_s,
    u"Clock"_s,
    u"Cpu"_s,
    u"Disk"_s,
    u"Dnd"_s,
    u"Github"_s,
    u"GlazewmWorkspaces"_s,
    u"Gpu"_s,
    u"KomorebiWorkspaces"_s,
    u"Language"_s,
    u"Launchpad"_s,
    u"Logitech"_s,
    u"Media"_s,
    u"Memory"_s,
    u"Microphone"_s,
    u"Network"_s,
    u"NetworkTraffic"_s,
    u"Notifications"_s,
    u"Obs"_s,
    u"PowerMenu"_s,
    u"PowerPlan"_s,
    u"QuickLaunch"_s,
    u"ServerMonitor"_s,
    u"Systray"_s,
    u"Taskbar"_s,
    u"Updates"_s,
    u"Volume"_s,
    u"Weather"_s,
    u"Wallpapers"_s,
    u"WindowSwitcher"_s,
    u"WindowsDesktops"_s,
};

// Messages on a PC with missing features, for example the machines of GitHub. The widgets have to load there as well.
const QStringList MISSING{
    u"Windows knows of no GPU"_s,
    u"Windows' Wi-Fi service is not available"_s,
    u"The access to notifications is turned off"_s,
    // Windows Server has neither of them
    uR"(Could not read the battery history\. - .*\(2\))"_s,
    uR"(Could not read Windows' network usage\. - .*\(0x80004001\))"_s,
};

} // namespace

class TestWidgets : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // Reads the real values of this PC and changes nothing
    void aBuiltInWidgetShowsWithoutAWarning_data()
    {
        QTest::addColumn<QString>("edge");
        // ctest runs this test in several parallel parts, see CMakeLists.txt. Without them, all widgets are tested.
        const int parts = std::max(qEnvironmentVariableIntValue("YASB_TEST_PARTS"), 1);
        const int part = qEnvironmentVariableIntValue("YASB_TEST_PART");
        for (qsizetype index = part; index < WIDGETS.size(); index += parts) {
            for (const QString &edge : {u"top"_s, u"left"_s})
                QTest::addRow("%s, %s", qPrintable(WIDGETS[index]), qPrintable(edge)) << edge;
        }
    }
    void aBuiltInWidgetShowsWithoutAWarning()
    {
        QFETCH(QString, edge);
        const QString name = QString::fromUtf8(QTest::currentDataTag()).section(u',', 0, 0);
        testkit::failOnWarnings(MISSING);
        // Otherwise the tray would load its hook into Explorer
        TrayIcons tray;
        // The window switcher only opens if there is a window, and looking up the real ones can take a while
        WindowTracker tracker;
        OpenWindow window;
        window.handle = OpenWindow::handleOf(0x7FFFFFF0);
        window.appId = u"path:C:\\a.exe"_s;
        window.title = u"One"_s;
        window.program = u"C:\\a.exe"_s;
        tracker.put(window);
        AudioCapture::setListening(false);
        // Otherwise winget and Scoop would be started
        updates::setTools({});
        QQmlEngine engine;
        addImageProviders(&engine);
        const QString yaml = u"bars: {a: {edge: %1, length: 100%, widgets: {center: [%2]}}}"_s.arg(edge, name);
        BarManager manager(config::validate(YamlValue::parse(yaml.toUtf8())), &engine);
        manager.createBars();
        QCOMPARE(manager.bars().size(), 1);
        BarWindow *bar = manager.bars().first();
        QQuickItem *widget = nullptr;
        QTRY_VERIFY((widget = testkit::findWidget(bar->contentItem(), name)) != nullptr);
        QTest::qWait(50);
        const auto windows = [] {
            return std::ranges::count_if(QGuiApplication::topLevelWindows(), &QWindow::isVisible);
        };
        const auto before = windows();
        for (const QByteArray &opener : {"togglePopup"_ba, "toggleCalendar"_ba, "open"_ba}) {
            if (widget->metaObject()->indexOfMethod(QByteArray(opener + "()").constData()) < 0)
                continue;
            QVERIFY(QMetaObject::invokeMethod(widget, opener.constData()));
            QTRY_VERIFY(windows() > before);
            QTest::qWait(50);
        }
        QCOMPARE(testkit::takeAlerts(), QStringList());
    }

private:
    testkit::Home m_home;
};

YASB_TEST(TestWidgets)
#include "tst_widgets.moc"
