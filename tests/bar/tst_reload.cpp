#include "support/testing.h"

#include "bar/bar_context.h"
#include "bar/bar_manager.h"
#include "bar/bar_window.h"

using testkit::expectLog;

class TestReload : public QObject
{
    Q_OBJECT

    std::unique_ptr<testkit::Home> m_home;
    std::unique_ptr<QQmlEngine> m_engine;
    std::unique_ptr<BarManager> m_manager;

    void start(const QByteArray &yaml)
    {
        m_home->config(u"config.yaml"_s, yaml);
        m_manager = std::make_unique<BarManager>(config::load(), m_engine.get());
        m_manager->createBars();
    }

    void saveConfig(const QByteArray &yaml)
    {
        m_home->config(u"config.yaml"_s, yaml);
        m_manager->reloadConfig();
    }

    QString layout(const QByteArray &color)
    {
        return m_home->config(u"layouts/top.qml"_s, "import Yasb.Bar\n\nBar {\n    color: '" + color + "'\n}\n");
    }

    QString widget(const QString &name, const QByteArray &text)
    {
        return m_home->widget(name, "import QtQuick\nText {\n    objectName: '" + name.toUtf8()
                                        + "'\n    property Item bar: null\n    text: '" + text + "'\n}\n");
    }

    // The bars are reloaded shortly after the last change, so wait for that
    void saved(const QString &path) { m_manager->fileChanged(path); }

    static QString text(const BarWindow *bar, const QString &name)
    {
        QList<QQuickItem *> items = {bar->item()};
        for (qsizetype index = 0; index < items.size(); ++index) {
            if (items[index]->objectName() == name)
                return items[index]->property("text").toString();
            items += items[index]->childItems();
        }
        return {};
    }

    static QColor color(const BarWindow *bar) { return bar->item()->property("color").value<QColor>(); }

private Q_SLOTS:
    void init()
    {
        m_home = std::make_unique<testkit::Home>();
        m_engine = std::make_unique<QQmlEngine>();
        m_engine->addImportPath(paths::qmlDir());
    }

    void cleanup()
    {
        m_manager.reset();
        testkit::takeAlerts();
        m_engine.reset();
        m_home.reset();
    }

    void anEditedLayoutReloadsInTheSameWindow()
    {
        const QString path = layout("#ff0000");
        start("bars: {a: {layout: top}}");
        const BarWindow *bar = m_manager->bars().first();
        const QQuickItem *before = bar->item();
        layout("#0000ff");
        saved(path);
        QTRY_COMPARE(color(bar), QColor(u"#0000ff"_s));
        QCOMPARE(m_manager->bars().first(), bar);
        QVERIFY(bar->item() != before);
    }

    void aBrokenLayoutKeepsTheBar()
    {
        const QString path = layout("#ff0000");
        start("bars: {a: {layout: top}}");
        const BarWindow *bar = m_manager->bars().first();
        const QQuickItem *before = bar->item();
        layout("#0000ff' nonsense '");
        expectLog(QtCriticalMsg, u"has errors, bars keep the current version"_s);
        saved(path);
        QStringList alerts;
        QVERIFY(QTest::qWaitFor([&] { return !(alerts = testkit::takeAlerts()).isEmpty(); }));
        QCOMPARE(alerts, QStringList{u"A QML file has errors"_s});
        QCOMPARE(bar->item(), before);
        layout("#00ff00");
        saved(path);
        QTRY_COMPARE(color(bar), QColor(u"#00ff00"_s));
    }

    void anEditedWidgetReloadsOnlyTheBarsUsingIt()
    {
        const QString path = widget(u"one"_s, "before");
        start("bars: {a: {widgets: {left: [one]}}, b: {edge: bottom}}");
        const BarWindow *bar = m_manager->bars()[0], *other = m_manager->bars()[1];
        const QQuickItem *otherItem = other->item();
        QTRY_COMPARE(text(bar, u"one"_s), u"before"_s);
        widget(u"one"_s, "after");
        saved(path);
        QTRY_COMPARE(text(bar, u"one"_s), u"after"_s);
        QCOMPARE(other->item(), otherItem);
    }

    void aWidgetFileAddedLaterShowsUp()
    {
        expectLog(QtCriticalMsg, u"Undefined widget"_s);
        start("bars: {a: {widgets: {left: [late]}}}");
        testkit::takeAlerts();
        saved(widget(u"late"_s, "here"));
        QTRY_COMPARE(text(m_manager->bars().first(), u"late"_s), u"here"_s);
    }

    void anEditedThemeIsSwappedIn()
    {
        const auto theme = [this](const QByteArray &color) {
            return m_home->config(u"themes/mine.qml"_s, "import Yasb.Themes\nTheme { colors.text: '" + color + "' }\n");
        };
        const QString path = theme("#ff0000");
        start("theme: mine\nbars: {a: {}}");
        const BarWindow *bar = m_manager->bars().first();
        const QQuickItem *item = bar->item();
        const auto shown = [bar] {
            return bar->context()->theme()->property("colors").value<QObject *>()->property("text").value<QColor>();
        };
        QCOMPARE(shown(), QColor(u"#ff0000"_s));
        theme("#0000ff");
        saved(path);
        QTRY_COMPARE(shown(), QColor(u"#0000ff"_s));
        QCOMPARE(bar->item(), item);
    }

    void otherQmlFilesAreLeftAlone()
    {
        layout("#ff0000");
        start("bars: {a: {layout: top}}");
        QVERIFY(m_manager->usesFile(paths::layoutsDir() + u"/TOP.qml"_s));
        QVERIFY(m_manager->usesFile(paths::widgetsDir() + u"/x/Part.qml"_s));
        QVERIFY(!m_manager->usesFile(paths::layoutsDir() + u"/backup.qml"_s));
        QVERIFY(!m_manager->usesFile(paths::configDir() + u"/widgets-old/x.qml"_s));
    }

    void changedWidgetsKeepTheWindow()
    {
        for (const QString &name : {u"one"_s, u"two"_s})
            widget(name, name.toUtf8());
        start("bars: {a: {widgets: {left: [one]}}, b: {edge: bottom}}");
        const QList<BarWindow *> before = m_manager->bars();
        const QQuickItem *otherItem = before[1]->item();
        saveConfig("bars: {a: {widgets: {left: [two]}}, b: {edge: bottom}}");
        QCOMPARE(m_manager->bars(), before);
        QCOMPARE(before[1]->item(), otherItem);
        QTRY_COMPARE(text(before[0], u"two"_s), u"two"_s);
    }

    void aChangedPlaceKeepsTheWindow()
    {
        start("bars: {a: {}}");
        const QList<BarWindow *> before = m_manager->bars();
        saveConfig("bars: {a: {edge: left, align: top, length: 300, thickness: 50, margin: {left: 7}}}");
        QCOMPARE(m_manager->bars(), before);
        QCOMPARE(before[0]->geometry(), QRect(7, 0, 50, 300));
        QCOMPARE(before[0]->item()->property("vertical").toBool(), true);
    }

    void otherChangesMakeNewBars()
    {
        start("bars: {a: {}}");
        saveConfig("bars: {b: {always_on_top: true}, c: {enabled: false}, d: {screens: ['**']}}");
        QStringList names;
        for (const BarWindow *bar : m_manager->bars())
            names.append(bar->name());
        QCOMPARE(names, (QStringList{u"b"_s, u"d"_s}));
        QVERIFY(m_manager->bars().first()->flags() & Qt::WindowStaysOnTopHint);
    }

    void aLayoutAddedWhileTheBarRunsIsFound()
    {
        start("bars: {a: {}}");
        layout("#123456");
        saveConfig("bars: {a: {layout: top}}");
        QCOMPARE(color(m_manager->bars().first()), QColor(u"#123456"_s));
        QCOMPARE(testkit::takeAlerts(), QStringList());
    }

    void aBrokenConfigKeepsTheBars()
    {
        start("bars: {a: {}}");
        const QList<BarWindow *> before = m_manager->bars();
        expectLog(QtCriticalMsg, u"validation error"_s);
        saveConfig("bars: {a: {edge: up}}");
        QCOMPARE(m_manager->bars(), before);
        QCOMPARE(testkit::takeAlerts(), QStringList{u"Failed to load recently updated config file."_s});
    }

    void anUnknownScreenHasNoBar()
    {
        expectLog(QtWarningMsg, u"Screen 'nope' from config not found"_s);
        start("bars: {a: {screens: [nope]}, b: {screens: [primary]}, c: {}}");
        // c is used on all screens without their own bar
        QCOMPARE(m_manager->bars().size(), 1);
        QCOMPARE(m_manager->bars().first()->name(), u"b"_s);
    }
};

YASB_TEST(TestReload)
#include "tst_reload.moc"
