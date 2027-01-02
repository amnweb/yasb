#include "services/komorebi/komorebi_feed.h"
#include "services/komorebi/komorebi_workspaces_model.h"
#include "support/testing.h"
#include "win/window/desktop.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QScreen>

#include <atomic>
#include <mutex>

namespace {

const QByteArray WORKSPACES = R"([
    {"name": "Code", "layout": {"Default": "BSP"}, "layer": "Tiling", "tile": true, "containers": {"elements": [
        {"windows": {"elements": [{"hwnd": 1, "title": "Editor"}, {"hwnd": 2, "title": "", "exe": "two.exe"}]}}]},
        "floating_windows": {"elements": [{"hwnd": 3, "title": "Floats"}, {"hwnd": 1, "title": "Again"}]}},
    {"name": null, "layout": {"Custom": []}, "tile": false, "containers": {"elements": []},
        "monocle_container": {"windows": {"elements": [{"hwnd": 4, "title": "Monocle"}]}},
        "maximized_window": {"hwnd": 5, "title": "Big"}, "floating_windows": [{"hwnd": 6, "title": "Old"}]},
    {"name": "Empty", "containers": {"elements": []}}])";

} // namespace

class TestKomorebi : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_running = true;
        m_pipe.clear();
        m_focused.clear();
        m_state = state(0);
        KomorebiFeed::setCommands({.isRunning = [this] { return bool(m_running); },
                                   .state =
                                       [this] {
                                           const std::lock_guard lock(m_mutex);
                                           return std::optional(m_state);
                                       },
                                   .subscribe =
                                       [this](const QString &pipe) {
                                           const std::lock_guard lock(m_mutex);
                                           m_pipe = pipe;
                                           // Opens the pipe in the same way as komorebi
                                           m_writer.reset(CreateFileW(win::wide(uR"(\\.\pipe\)"_s + pipe),
                                                                      GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0,
                                                                      nullptr));
                                           return QString();
                                       },
                                   .focus =
                                       [this](int monitor, int workspace) {
                                           Sleep(30);
                                           const std::lock_guard lock(m_mutex);
                                           m_focused.append({monitor, workspace});
                                       }});
    }
    void cleanup()
    {
        m_writer.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        // Let the thread of the listener end before the functions it calls are destroyed
        QTest::qWait(50);
    }

    void theWorkspacesAreThoseOfTheBarsMonitor()
    {
        KomorebiWorkspacesModel model;
        QVERIFY(!model.connected());
        QTRY_COMPARE(model.workspaces().size(), 3);
        QCOMPARE(model.monitorIndex(), 1);
        const QVariantMap code = model.workspaces()[0].toMap(), second = model.workspaces()[1].toMap(),
                          empty = model.workspaces()[2].toMap();
        QVERIFY(code[u"active"_s].toBool() && code[u"focused"_s].toBool() && code[u"tile"_s].toBool());
        QCOMPARE(code[u"windowCount"_s].toInt(), 3);
        QCOMPARE(code[u"layout"_s].toString(), u"BSP"_s);
        QCOMPARE(second[u"name"_s].toString(), QString());
        QCOMPARE(second[u"layout"_s].toString(), u"Custom"_s);
        QCOMPARE(second[u"windowCount"_s].toInt(), 3);
        QVERIFY(second[u"monocle"_s].toBool() && second[u"maximized"_s].toBool() && !second[u"tile"_s].toBool());
        QVERIFY(!empty[u"populated"_s].toBool() && empty[u"icons"_s].toList().isEmpty());

        model.setProperty("appIcons", QVariantMap{{u"enabledActive"_s, true}, {u"hideFloating"_s, true}});
        const QVariantList icons = model.workspaces()[0].toMap()[u"icons"_s].toList();
        QCOMPARE(icons.size(), 2);
        QCOMPARE(icons[1].toMap()[u"title"_s].toString(), u"two.exe"_s);
        // A screen that doesn't exist
        model.setProperty("screenName", u"Other"_s);
        QCOMPARE(model.monitorIndex(), -1);
        QVERIFY(model.connected() && model.workspaces().isEmpty());
    }

    void eachNotificationIsReadWholeAndTheEndIsToo()
    {
        KomorebiWorkspacesModel model;
        QTRY_VERIFY(model.connected());
        // Larger than the buffer of the pipe
        QJsonObject long_ = state(2);
        long_.insert(u"padding"_s, QString(1'500'000, u'x'));
        QVERIFY(send(long_));
        QTRY_VERIFY(model.workspaces()[2].toMap()[u"active"_s].toBool());
        testkit::expectLog(QtWarningMsg, u"could not read"_s);
        QVERIFY(send(QJsonObject()));
        QVERIFY(send(state(1)));
        QTRY_VERIFY(model.workspaces()[1].toMap()[u"active"_s].toBool());
        m_running = false;
        m_writer.reset();
        QTRY_VERIFY(!model.connected());
        QVERIFY(model.workspaces().isEmpty());
    }

    void aPausedKomorebiIsNotSubscribed()
    {
        m_state.insert(u"is_paused"_s, true);
        KomorebiWorkspacesModel model;
        QTRY_VERIFY(model.connected() && model.paused());
        const std::lock_guard lock(m_mutex);
        QVERIFY(m_pipe.isEmpty());
    }

    void fastScrollingOnlySwitchesToTheLast()
    {
        KomorebiWorkspacesModel model;
        QTRY_VERIFY(model.connected());
        // Before the first workspace
        model.switchWorkspace(120);
        for (const int index : {0, 1, 0, 1, 7})
            model.activateWorkspace(index);
        const auto focused = [this] {
            const std::lock_guard lock(m_mutex);
            return m_focused;
        };
        const QList<std::pair<int, int>> firstAndLast{{1, 2}, {1, 1}};
        QTRY_COMPARE(focused(), firstAndLast);
        // No other command is sent
        QTest::qWait(100);
        QCOMPARE(focused(), firstAndLast);
    }

    void widgetsShareAListenerThatEndsWithTheLast()
    {
        auto first = std::make_unique<KomorebiWorkspacesModel>();
        QTRY_VERIFY(first->connected());
        const QString pipe = m_pipe;
        auto second = std::make_unique<KomorebiWorkspacesModel>();
        // Available immediately
        QVERIFY(second->connected());
        first.reset();
        QTest::qWait(50);
        QVERIFY(second->connected());
        QCOMPARE(m_pipe, pipe);
        second.reset();
        QTRY_VERIFY(!send(state(0)));
    }

private:
    static QJsonObject state(int focused)
    {
        const auto monitor = qint64(win::monitorOf(QGuiApplication::primaryScreen()));
        const QJsonObject own{
            {u"id"_s, monitor},
            {u"workspaces"_s,
             QJsonObject{{u"elements"_s, QJsonDocument::fromJson(WORKSPACES).array()}, {u"focused"_s, focused}}}};
        return {{u"monitors"_s,
                 QJsonObject{{u"elements"_s, QJsonArray{QJsonObject{{u"id"_s, 5}}, own}}, {u"focused"_s, 1}}}};
    }

    bool send(const QJsonObject &state)
    {
        const QByteArray message =
            QJsonDocument(QJsonObject{{u"event"_s, QJsonObject{{u"type"_s, u"Show"_s}}}, {u"state"_s, state}}).toJson();
        DWORD written = 0;
        return WriteFile(m_writer.get(), message.data(), DWORD(message.size()), &written, nullptr)
               && written == DWORD(message.size());
    }

    std::mutex m_mutex;
    std::atomic<bool> m_running = true;
    QJsonObject m_state;
    QString m_pipe;
    win::Handle m_writer;
    QList<std::pair<int, int>> m_focused;
};

YASB_TEST(TestKomorebi)
#include "tst_komorebi.moc"
