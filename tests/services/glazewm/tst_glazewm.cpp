#include "services/glazewm/glazewm_binding_modes.h"
#include "services/glazewm/glazewm_tiling.h"
#include "services/glazewm/glazewm_workspace_list.h"
#include "support/fake_server.h"
#include "support/testing.h"

namespace {

const QByteArray MONITORS = R"({"monitors": [{"handle": 1, "children": [
    {"type": "workspace", "name": "10", "displayName": "Ten", "isDisplayed": true, "hasFocus": false, "children": []},
    {"type": "workspace", "name": "2", "isDisplayed": true, "hasFocus": true, "children": [
        {"type": "window", "handle": 11, "title": "One", "state": {"type": "tiling"}},
        {"type": "split", "children": [
            {"type": "window", "handle": 12, "title": "", "processName": "two", "state": {"type": "floating"}},
            {"type": "window", "handle": 13, "title": "Three", "state": {"type": "tiling"}}]}]},
    {"type": "other"}]}, {"children": []}]})";

} // namespace

class TestGlazewm : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_received.clear();
        m_answers.clear();
        m_server = std::make_unique<testkit::FakeServer>([this](QWebSocket *client, const QString &text) {
            m_received.append(text);
            testkit::FakeServer::send(client, {{u"messageType"_s, u"client_response"_s},
                                               {u"clientMessage"_s, text},
                                               {u"data"_s, m_answers.value(text)},
                                               {u"success"_s, true}});
        });
    }

    void workspacesAreSortedAndCountTheirWindows()
    {
        m_answers[u"query monitors"_s] = QJsonDocument::fromJson(MONITORS).object();
        GlazewmWorkspaceList list;
        list.setProperty("monitorExclusive", false);
        join(list);
        QTRY_COMPARE(list.workspaces().size(), 2);
        const QVariantMap two = list.workspaces()[0].toMap(), ten = list.workspaces()[1].toMap();
        QCOMPARE(two[u"name"_s].toString(), u"2"_s);
        QCOMPARE(two[u"status"_s].toString(), u"focused_populated"_s);
        QCOMPARE(two[u"windowCount"_s].toInt(), 3);
        QVERIFY(two[u"icons"_s].toList().isEmpty());
        QCOMPARE(ten[u"displayName"_s].toString(), u"Ten"_s);
        QCOMPARE(ten[u"status"_s].toString(), u"empty"_s);

        list.setProperty("appIcons", QVariantMap{{u"enabledActive"_s, true}, {u"hideFloating"_s, true}});
        QVariantList icons = list.workspaces()[0].toMap()[u"icons"_s].toList();
        QCOMPARE(icons.size(), 2);
        QCOMPARE(icons[1].toMap()[u"title"_s].toString(), u"Three"_s);
        list.setProperty("appIcons", QVariantMap{{u"enabledActive"_s, true}, {u"maxIcons"_s, 1}});
        QCOMPARE(list.workspaces()[0].toMap()[u"icons"_s].toList().size(), 1);
        list.setProperty("appIcons", QVariantMap{{u"enabledActive"_s, true}, {u"enabledFocused"_s, false}});
        QVERIFY(list.workspaces()[0].toMap()[u"icons"_s].toList().isEmpty());

        // There is no workspace on this screen
        list.setProperty("monitorExclusive", true);
        QVERIFY(list.workspaces().isEmpty());
        list.switchWorkspace(120);
        list.setProperty("monitorExclusive", false);
        list.switchWorkspace(-120);
        list.activateWorkspace(u"2"_s);
        QTRY_VERIFY(m_received.contains(u"command focus --workspace 2"_s));
        QVERIFY(m_received.contains(u"command focus --prev-active-workspace-on-monitor"_s));
        QVERIFY(m_received.contains(u"command focus --next-active-workspace"_s));
    }

    void namesAreSortedByTheirNumbers()
    {
        QStringList names{u"10"_s, u"b2"_s, u"B10"_s, u"9"_s, u"a"_s, u"b"_s, u"02x"_s};
        std::ranges::stable_sort(names, GlazewmWorkspaceList::isBefore);
        QCOMPARE(names, QStringList({u"02x"_s, u"9"_s, u"10"_s, u"a"_s, u"b"_s, u"b2"_s, u"B10"_s}));
    }

    void aBurstOfEventsAsksOnce()
    {
        m_answers[u"query tiling-direction"_s] = {{u"tilingDirection"_s, u"horizontal"_s}};
        GlazewmTiling tiling;
        join(tiling);
        QTRY_COMPARE(tiling.direction(), u"horizontal"_s);
        m_answers[u"query tiling-direction"_s] = {{u"tilingDirection"_s, u"vertical"_s}};
        for (int event = 0; event < 3; ++event)
            m_server->sendAll({{u"messageType"_s, u"event_subscription"_s}, {u"data"_s, QJsonObject()}});
        QTRY_COMPARE(tiling.direction(), u"vertical"_s);
        QCOMPARE(m_received.count(u"query tiling-direction"_s), 2);
        tiling.toggleTilingDirection();
        QTRY_COMPARE(m_received.last(), u"command toggle-tiling-direction"_s);
    }

    void aBindingModeHasItsNames()
    {
        m_answers[u"query binding-modes"_s] = QJsonDocument::fromJson(R"({"bindingModes": [{"name": "resize"}]})")
                                                  .object();
        GlazewmBindingModes modes;
        // There is no binding mode and no connection
        modes.disableBindingMode();
        join(modes);
        QTRY_VERIFY(modes.active());
        QCOMPARE(modes.displayName(), u"resize"_s);
        modes.disableBindingMode();
        QTRY_COMPARE(m_received.last(), u"command wm-disable-binding-mode --name resize"_s);
    }

    void aReloadedWidgetKeepsTheConnection()
    {
        m_answers[u"query tiling-direction"_s] = {{u"tilingDirection"_s, u"vertical"_s}};
        auto before = std::make_unique<GlazewmTiling>();
        join(*before);
        QTRY_COMPARE(before->direction(), u"vertical"_s);
        const auto asked = m_received.size();
        auto after = std::make_unique<GlazewmTiling>();
        join(*after);
        QCOMPARE(after->direction(), u"vertical"_s);
        before.reset();
        QTest::qWait(50);
        QVERIFY(after->connected());
        QCOMPARE(m_server->clients.size(), 1);
        QCOMPARE(m_received.size(), asked);
        after.reset();
        QTRY_COMPARE(m_server->clients.first()->state(), QAbstractSocket::UnconnectedState);
    }

    void itIsOfflineOnceGlazewmQuits()
    {
        m_answers[u"query tiling-direction"_s] = {{u"tilingDirection"_s, u"vertical"_s}};
        GlazewmTiling tiling;
        join(tiling);
        QTRY_COMPARE(tiling.direction(), u"vertical"_s);
        m_server.reset();
        QTRY_VERIFY(!tiling.connected());
        QCOMPARE(tiling.direction(), QString());
    }

private:
    void join(GlazewmConnection &connection)
    {
        connection.setProperty("serverUri", u"ws://localhost:%1"_s.arg(m_server->port()));
        QTRY_VERIFY(connection.connected());
        // With localhost it would take Windows 2 seconds to connect, because ::1 is tried first
        QCOMPARE(m_server->clients.last()->requestUrl().host(), u"127.0.0.1"_s);
    }

    std::unique_ptr<testkit::FakeServer> m_server;
    QStringList m_received;
    QHash<QString, QJsonObject> m_answers;
};

YASB_TEST(TestGlazewm)
#include "tst_glazewm.moc"
