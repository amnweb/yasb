#include "support/testing.h"

#include "bar/auto_hide.h"
#include "bar/bar_context.h"
#include "bar/bar_manager.h"
#include "bar/bar_window.h"
#include "bar/geometry.h"
#include "bar/hotkey.h"
#include "config/widget_files.h"

using testkit::expectLog;

namespace {

const QRect SCREEN(1920, 0, 1920, 1080);

BarConfig barConfig(const QByteArray &yaml)
{
    return config::validate(YamlValue::parse("bars: {a: " + yaml + "}")).bars.first().second;
}

} // namespace

class TestBar : public QObject
{
    Q_OBJECT

    std::unique_ptr<testkit::Home> m_home;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<BarManager> m_manager;

    BarWindow *show(const QByteArray &yaml)
    {
        m_manager = std::make_unique<BarManager>(config::validate(YamlValue::parse("bars: {a: " + yaml + "}")),
                                                 m_engine.get());
        m_manager->createBars();
        return m_manager->bars().value(0);
    }

    // The window at the edge of the screen that shows a hidden bar
    static QWindow *edgeWindow()
    {
        const QList<QWindow *> windows = QGuiApplication::topLevelWindows();
        const auto found = std::ranges::find_if(
            windows, [](const QWindow *window) { return window->flags().testFlag(Qt::WindowDoesNotAcceptFocus); });
        return found == windows.end() ? nullptr : *found;
    }

    QByteArray layout(const QString &name, const QByteArray &body)
    {
        m_home->config(u"layouts/%1.qml"_s.arg(name), "import QtQuick\nimport Yasb.Bar\n\n" + body);
        return "{layout: " + name.toUtf8();
    }

private Q_SLOTS:
    void init()
    {
        m_home = std::make_unique<testkit::Home>();
        m_engine = std::make_unique<QQmlEngine>();
        addImageProviders(m_engine.get());
    }

    void cleanup()
    {
        m_manager.reset();
        testkit::takeAlerts();
        m_engine.reset();
        m_home.reset();
    }

    void lengthStaysInsideTheMargins_data()
    {
        QTest::addColumn<QByteArray>("yaml");
        QTest::addColumn<int>("content");
        QTest::addColumn<int>("expected");
        QTest::newRow("pixels") << "length: 600"_ba << 0 << 600;
        QTest::newRow("percent") << "length: 50%"_ba << 0 << 960;
        QTest::newRow("full") << "length: 100%"_ba << 0 << 1904;
        QTest::newRow("auto") << "length: auto"_ba << 300 << 300;
        QTest::newRow("auto clamped") << "length: auto"_ba << 5000 << 1904;
        QTest::newRow("pixels clamped") << "length: 5000"_ba << 0 << 1904;
        QTest::newRow("vertical") << "edge: left, length: 100%"_ba << 0 << 1072;
    }

    void lengthStaysInsideTheMargins()
    {
        QFETCH(const QByteArray, yaml);
        QFETCH(const int, content);
        QFETCH(const int, expected);
        const BarConfig config = barConfig("{margin: {top: 4, left: 8, bottom: 4, right: 8}, " + yaml + "}");
        QCOMPARE(barLength(config, SCREEN, content), expected);
    }

    void sitsOnItsEdge_data()
    {
        QTest::addColumn<QByteArray>("yaml");
        QTest::addColumn<QRect>("expected");
        QTest::newRow("top") << "edge: top"_ba << QRect(2580, 4, 600, 30);
        QTest::newRow("bottom") << "edge: bottom"_ba << QRect(2580, 1046, 600, 30);
        QTest::newRow("left") << "edge: left"_ba << QRect(1928, 240, 30, 600);
        QTest::newRow("right") << "edge: right"_ba << QRect(3802, 240, 30, 600);
        QTest::newRow("align left") << "align: left"_ba << QRect(1928, 4, 600, 30);
        QTest::newRow("align right") << "align: right"_ba << QRect(3232, 4, 600, 30);
        QTest::newRow("align top") << "edge: left, align: top"_ba << QRect(1928, 4, 30, 600);
        QTest::newRow("align bottom") << "edge: left, align: bottom"_ba << QRect(1928, 476, 30, 600);
    }

    void sitsOnItsEdge()
    {
        QFETCH(const QByteArray, yaml);
        QFETCH(const QRect, expected);
        const BarConfig config = barConfig("{thickness: 30, margin: {top: 4, left: 8, bottom: 4, right: 8}, " + yaml
                                           + "}");
        QCOMPARE(barGeometry(config, SCREEN, 600), expected);
    }

    void monitorsThatSwapDevicesHaveMoved()
    {
        using Monitors = QMap<QString, QString>;
        const Monitors before = {{u"1"_s, u"dell"_s}, {u"2"_s, u"lg"_s}};
        QCOMPARE(BarManager::movedMonitors(before, before), QStringList());
        QCOMPARE(BarManager::movedMonitors(before, {{u"1"_s, u"lg"_s}, {u"2"_s, u"dell"_s}}).size(), 2);
        QCOMPARE(BarManager::movedMonitors(before, {{u"1"_s, u"dell"_s}}), QStringList());
        QCOMPARE(BarManager::movedMonitors(before, {{u"1"_s, u"dell"_s}, {u"2"_s, u"new"_s}}), QStringList());
    }

    void showsAtItsScreensEdge()
    {
        BarWindow *bar = show("{edge: bottom, thickness: 30, margin: {left: 5, right: 5, bottom: 5}}");
        const QRect screen = bar->targetScreen()->geometry();
        QCOMPARE(bar->geometry(), QRect(5, screen.height() - 35, screen.width() - 10, 30));
        QTRY_VERIFY(bar->isVisible());
        QCOMPARE(bar->title(), u"YasbBar"_s);
        QCOMPARE(bar->context()->name(), u"a"_s);
        QCOMPARE(bar->context()->edge(), u"bottom"_s);
        QVERIFY(bar->item());
    }

    void autoLengthFitsTheContent()
    {
        BarWindow *bar = show(layout(u"fit"_s, "BarBase { implicitWidth: 120 }") + ", length: auto, align: right}");
        const int full = bar->targetScreen()->geometry().width();
        QCOMPARE(bar->width(), full);
        QCOMPARE(bar->item()->width(), 120);
        QCOMPARE(bar->item()->x(), full - 120);
        bar->item()->setImplicitWidth(200);
        QCOMPARE(bar->item()->width(), 200);
        QCOMPARE(bar->width(), full);
    }

    void widgetsComeInTheOrderOfTheConfig()
    {
        for (const QString &name : {u"One"_s, u"me.two"_s})
            m_home->widget(name, "import QtQuick\nText { text: '" + name.toUtf8() + "' }");
        BarWindow *bar = show("{widgets: {left: [me.two, one]}}");
        const QVariantList left = bar->context()->widgets()[u"left"_s].toList();
        QCOMPARE(left.size(), 2);
        QCOMPARE(left[0].toMap()[u"name"_s], u"me.two"_s);
        // QML rejects a file if the case of its name is different on the disk
        QVERIFY2(left[1].toMap()[u"url"_s].toString().endsWith(u"/widgets/One/One.qml"_s),
                 qPrintable(left[1].toMap()[u"url"_s].toString()));
        QCOMPARE(testkit::takeAlerts(), QStringList());
    }

    void widgetsAndSlotsThatAreMissingAreReported()
    {
        expectLog(QtCriticalMsg, u"Undefined widget"_s);
        expectLog(QtWarningMsg, u"has no slot 'nowhere'"_s);
        show("{widgets: {left: [NotThere], nowhere: [Clock]}}");
        QCOMPARE(testkit::takeAlerts(),
                 (QStringList{u"Some widgets aren't shown"_s, u"Undefined widget(s) in config.yaml"_s}));
    }

    void closingDoesNotCallIntoADeletedLayout()
    {
        m_home->widget(u"note"_s, "import QtQuick\n"
                                  "Item {\n"
                                  "    property Item bar: null\n"
                                  "    Component.onCompleted: visibleChanged.connect(bar.count)\n"
                                  "}");
        const BarWindow *bar = show(layout(u"counter"_s, "Bar {\n"
                                                         "    property int changes: 0\n"
                                                         "    function count() { changes = changes + 1 }\n"
                                                         "}")
                                    + ", widgets: {left: [note, note]}}");
        QTRY_VERIFY(testkit::findWidget(bar->item(), u"note"_s));
        const int before = bar->item()->property("changes").toInt();
        testkit::findWidget(bar->item(), u"note"_s)->setVisible(false);
        QCOMPARE(bar->item()->property("changes").toInt(), before + 1);
        testkit::failOnWarnings();
        m_manager.reset();
    }

    void theThemeOutlivesWhatAWidgetClosesWithTheBar()
    {
        m_home->config(u"widgets/note/qmldir"_s, "singleton Panels Panels.qml\n");
        m_home->config(u"widgets/note/Panels.qml"_s,
                       "pragma Singleton\n"
                       "import QtQuick\n"
                       "QtObject {\n"
                       "    id: panels\n"
                       "    property Component panel: QtObject {\n"
                       "        property QtObject theme: null\n"
                       "        property color text: theme.colors.text\n"
                       "    }\n"
                       "    function open(theme) { return panel.createObject(panels, {theme: theme}) }\n"
                       "}");
        m_home->widget(u"note"_s, "import QtQuick\n"
                                  "Item {\n"
                                  "    property Item bar: null\n"
                                  "    property QtObject panel: null\n"
                                  "    Component.onCompleted: panel = Panels.open(bar.theme)\n"
                                  "    Component.onDestruction: panel.destroy()\n"
                                  "}");
        const BarWindow *bar = show("{widgets: {left: [note]}}");
        QTRY_VERIFY(testkit::findWidget(bar->item(), u"note"_s));
        QVERIFY(testkit::findWidget(bar->item(), u"note"_s)->property("panel").value<QObject *>());
        const QPointer<QObject> theme = bar->context()->theme();
        testkit::failOnWarnings();
        m_manager.reset();
        QVERIFY(!theme);
    }

    void replacedContentIsDeletedBeforeItsBar()
    {
        BarWindow *bar = show("{}");
        QStringList deleted;
        connect(bar, &QObject::destroyed, this, [&] { deleted.append(u"bar"_s); });
        connect(bar->item(), &QObject::destroyed, this, [&] { deleted.append(u"replaced layout"_s); });
        const BarConfig config = bar->config();
        bar->applyConfig(config);
        connect(bar->item(), &QObject::destroyed, this, [&] { deleted.append(u"layout"_s); });
        m_manager.reset();
        QCOMPARE(deleted.size(), 3);
        QCOMPARE(deleted.last(), u"bar"_s);
    }

    void aWidgetThatNoLongerFitsIsLeftOut()
    {
        m_home->widget(u"Clock"_s, "import QtQuick\nText {}");
        m_home->config(u"widgets/Clock/manifest.json"_s, R"({"id": "clock", "version": 0})");
        const QString file = widgets::find(u"clock"_s);
        QVERIFY2(file.contains(u"/Yasb/Widgets/Clock/"_s), qPrintable(file));
        expectLog(QtCriticalMsg, u"no longer fit this YASB"_s);
        show("{widgets: {left: [Clock]}}");
        QCOMPARE(testkit::takeAlerts(), QStringList{u"Some of your widgets no longer fit this YASB"_s});
    }

    void aBrokenLayoutFallsBackToTheBuiltInBar()
    {
        const QByteArray yaml = layout(u"broken"_s, "BarBase { nonsense: 1 }");
        expectLog(QtCriticalMsg, u"using the built-in bar"_s);
        const BarWindow *bar = show(yaml + "}");
        QVERIFY(bar->item());
        QVERIFY(!bar->showsItsFile());
        QCOMPARE(testkit::takeAlerts(), QStringList{u"Failed to load the layout of bar 'a'"_s});
    }

    void aLayoutHasToBeABar()
    {
        const QByteArray yaml = layout(u"item"_s, "Item {}");
        expectLog(QtCriticalMsg, u"is not a bar"_s);
        QVERIFY(!show(yaml + "}")->showsItsFile());
    }

    void aMissingThemeGivesTheDefaultOne()
    {
        expectLog(QtCriticalMsg, u"Theme 'gone' not found"_s);
        const BarWindow *bar = show("{theme: gone}");
        QVERIFY(bar->context()->theme());
        QCOMPARE(testkit::takeAlerts(), QStringList{u"Failed to load the theme of bar 'a'"_s});
    }

    void edgeCurvesGrowAFullWidthBarOnly()
    {
        const QByteArray yaml = layout(u"curved"_s, "BarBase { property real edgeRadius: 12 }");
        const BarWindow *bar = show(yaml + ", thickness: 30}");
        QCOMPARE(bar->height(), 42);
        QCOMPARE(bar->item()->height(), 30);
        // Clicks next to the rounded corners go to the window below
        QVERIFY(!bar->mask().contains(QPoint(bar->width() / 2, 35)));
        QVERIFY(bar->mask().contains(QPoint(5, 35)));
        QCOMPARE(show(yaml + ", thickness: 30, length: 50%}")->height(), 30);
    }

    void hidesAndShowsWithEachAnimation_data()
    {
        QTest::addColumn<QByteArray>("type");
        for (const char *type : {"none", "slide", "fade"})
            QTest::newRow(type) << QByteArray(type);
    }

    void hidesAndShowsWithEachAnimation()
    {
        QFETCH(const QByteArray, type);
        BarWindow *bar = show("{animation: {type: " + type + ", duration: 20}}");
        QTRY_VERIFY(bar->isVisible());
        QTRY_COMPARE(bar->opacity(), 1);
        const QRect resting = bar->geometry();
        m_manager->runAction(BarAction::Hide, u"another screen"_s);
        QTest::qWait(50);
        QVERIFY(bar->isVisible());
        m_manager->runAction(BarAction::Toggle, bar->targetScreen()->name());
        QTRY_VERIFY(!bar->isVisible());
        // If the bar is toggled during its animation, the last call wins
        bar->showBar();
        bar->hideBar();
        bar->showBar();
        QTRY_VERIFY(bar->isVisible());
        QTRY_COMPARE(bar->opacity(), 1);
        QTRY_COMPARE(bar->geometry(), resting);
    }

    void aSecondToggleShowsTheBarAgain_data() { hidesAndShowsWithEachAnimation_data(); }

    void aSecondToggleShowsTheBarAgain()
    {
        QFETCH(const QByteArray, type);
        BarWindow *bar = show("{animation: {type: " + type + ", duration: 50}}");
        QTRY_COMPARE(bar->opacity(), 1);
        QTest::qWait(80);
        bar->runAction(BarAction::Toggle);
        bar->runAction(BarAction::Toggle);
        QTest::qWait(200);
        QVERIFY(bar->isVisible());
        bar->runAction(BarAction::Toggle);
        bar->runAction(BarAction::Toggle);
        bar->runAction(BarAction::Toggle);
        QTest::qWait(250);
        QVERIFY(!bar->isVisible());
    }

    void autoHideOffShowsTheBar_data() { hidesAndShowsWithEachAnimation_data(); }

    void autoHideOffShowsTheBar()
    {
        QFETCH(const QByteArray, type);
        BarWindow *bar = show("{auto_hide: always, animation: {type: " + type + ", duration: 50}}");
        QTRY_COMPARE(bar->opacity(), 1);
        QTest::qWait(80);
        bar->hideBar();
        bar->context()->setAutoHide(false);
        QTest::qWait(200);
        QVERIFY(bar->isVisible());
    }

    void onlyUsedSlotsAreReportedAsMissing()
    {
        QTest::failOnWarning(QRegularExpression(u"has no slot 'empty'"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"has no slot 'used'"_s));
        show("{widgets: {empty: [], used: [Clock]}}");
    }

    void theMouseTurnsAHidingBarAround_data()
    {
        QTest::addColumn<QByteArray>("type");
        QTest::addColumn<bool>("overBar");
        QTest::newRow("slide, bar") << "slide"_ba << true;
        QTest::newRow("slide, edge") << "slide"_ba << false;
        QTest::newRow("fade, bar") << "fade"_ba << true;
        QTest::newRow("fade, edge") << "fade"_ba << false;
    }

    void theMouseTurnsAHidingBarAround()
    {
        QFETCH(const QByteArray, type);
        QFETCH(const bool, overBar);
        QCursor::setPos(400, 400);
        BarWindow *bar = show("{auto_hide: always, animation: {type: " + type + ", duration: 1000}}");
        const QRect resting = bar->geometry();
        QWindow *edge = edgeWindow();
        QVERIFY(edge);
        QTRY_VERIFY(edge->isVisible());
        const QSignalSpy changed(bar, &QWindow::visibleChanged);
        QTest::qWait(200);
        QEnterEvent enter({400, 0}, {400, 0}, {400, 0});
        QCoreApplication::sendEvent(overBar ? bar : edge, &enter);
        QTest::qWait(400);
        QCOMPARE(changed.count(), 0);
        QCOMPARE(bar->geometry(), resting);
        QCOMPARE(bar->opacity(), 1);
    }

    void leavingTheEdgeHidesTheBar()
    {
        QCursor::setPos(5, 400);
        const BarWindow *bar = show(
            "{auto_hide: always, length: 50%, margin: {top: 20}, animation: {type: slide, duration: 50}}");
        QWindow *edge = edgeWindow();
        QVERIFY(edge);
        QTRY_VERIFY(edge->isVisible() && !bar->isVisible());
        QCursor::setPos(5, 0);
        QEnterEvent enter({5, 0}, {5, 0}, {5, 0});
        QCoreApplication::sendEvent(edge, &enter);
        QTRY_VERIFY(bar->isVisible());
        // Between the edge and the bar
        QCursor::setPos(5, 10);
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(edge, &leave);
        QTest::qWait(1000);
        QVERIFY(bar->isVisible());
        QCursor::setPos(5, 400);
        QTRY_VERIFY(!bar->isVisible());
    }

    void autoHideSwitchesFromQml()
    {
        BarWindow *bar = show("{auto_hide: always}");
        QVERIFY(bar->autoHide());
        QSignalSpy changed(bar->context(), &BarContext::autoHideChanged);
        bar->context()->setAutoHide(false);
        QVERIFY(!bar->autoHide());
        QCOMPARE(changed.count(), 1);
        bar->context()->setAutoHide(true);
        QVERIFY(bar->autoHide());
    }

    void aWidgetsHotkeyRunsItsHandler()
    {
        m_home->widget(u"Keys"_s,
                       "import QtQuick\nimport Yasb\nText {\n"
                       "    property int count: 0\n    property Item bar: null\n"
                       "    objectName: 'keys'\n"
                       "    Hotkey { keys: 'ctrl+alt+shift+f24'; screen: 'primary'; onActivated: count++ }\n}");
        BarWindow *bar = show("{widgets: {left: [Keys]}}");
        const auto hotkeys = [&] {
            QList<QQuickItem *> items = {bar->item()};
            for (qsizetype index = 0; index < items.size(); ++index) {
                if (items[index]->objectName() == u"keys"_s)
                    return items[index];
                items += items[index]->childItems();
            }
            return static_cast<QQuickItem *>(nullptr);
        };
        QTRY_VERIFY(hotkeys());
        m_manager->hotkeys().press(*win::parseHotkey(u"Ctrl + Alt + Shift + F24"_s));
        QCOMPARE(hotkeys()->property("count").toInt(), 1);
        m_manager->hotkeys().press(*win::parseHotkey(u"ctrl+f24"_s));
        QCOMPARE(hotkeys()->property("count").toInt(), 1);
    }

    void hotkeysAreParsed()
    {
        using win::KeyCombination;
        QCOMPARE(win::parseHotkey(u"win+c"_s), (KeyCombination{MOD_WIN, 'C'}));
        QCOMPARE(win::parseHotkey(u"alt + numpad5"_s), (KeyCombination{MOD_ALT, VK_NUMPAD5}));
        QCOMPARE(win::parseHotkey(u"f12"_s), (KeyCombination{0, VK_F12}));
        QCOMPARE(win::parseHotkey(QString()), std::nullopt);
        for (const QString &bad : {u"ctrl"_s, u"a+b"_s, u"ctrl+f25"_s, u"ctrl+nope"_s}) {
            expectLog(QtWarningMsg, u"Invalid hotkey"_s);
            QCOMPARE(win::parseHotkey(bad), std::nullopt);
        }
    }
};

YASB_TEST(TestBar)
#include "tst_bar.moc"
