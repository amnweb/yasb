#include "services/obs/obs_studio.h"
#include "support/fake_server.h"
#include "support/testing.h"

namespace {

const QString SALT = u"salt"_s, CHALLENGE = u"challenge"_s;

QVariantMap named(const QString &name, bool muted)
{
    return {{u"name"_s, name}, {u"muted"_s, muted}};
}

} // namespace

class TestObs : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_password.clear();
        m_requests.clear();
        m_answers = {{u"GetSceneList"_s, QJsonDocument::fromJson(R"({"currentProgramSceneName": "Gameplay",
                         "scenes": [{"sceneName": "Break"}, {"sceneName": "Gameplay"}]})")
                                             .object()},
                     {u"GetSpecialInputs"_s,
                      {{u"desktop1"_s, u"Desktop Audio"_s}, {u"mic1"_s, QJsonValue()}, {u"mic2"_s, u"Mic"_s}}}};
        startServer(0);
    }

    void itReadsWhatObsIsDoing()
    {
        m_answers.insert(u"GetRecordStatus"_s, {{u"outputActive"_s, true}, {u"outputDuration"_s, 5000}});
        m_answers.insert(u"GetStudioModeEnabled"_s, {{u"studioModeEnabled"_s, true}});
        m_answers.insert(u"GetInputMute"_s, {{u"inputMuted"_s, true}});
        ObsStudio obs;
        join(obs);
        QTRY_COMPARE(obs.microphone(), named(u"Mic"_s, true));
        QCOMPARE(obs.desktopAudio(), named(u"Desktop Audio"_s, true));
        QCOMPARE(obs.scene(), u"Gameplay"_s);
        QCOMPARE(obs.scenes(), QStringList({u"Gameplay"_s, u"Break"_s}));
        QCOMPARE(obs.recording(), (QVariantMap{{u"active"_s, true}, {u"paused"_s, false}, {u"duration"_s, 5000}}));
        QVERIFY(obs.studioMode() && !obs.virtualCam());
        // The duration is updated during the recording
        m_answers[u"GetRecordStatus"_s] = {{u"outputActive"_s, true}, {u"outputDuration"_s, 6000}};
        QTRY_COMPARE(obs.recording()[u"duration"_s].toInt(), 6000);
    }

    void eventsKeepItCurrent()
    {
        ObsStudio obs;
        QSignalSpy saved(&obs, &ObsStudio::replaySaved);
        join(obs);
        // Wait for all initial requests, so that a late response can't overwrite an event
        QTRY_VERIFY(m_requests.size() >= 9);
        QTRY_COMPARE(obs.microphone()[u"name"_s].toString(), u"Mic"_s);
        QVERIFY(!obs.replayBuffer()[u"available"_s].toBool());
        m_answers.insert(u"GetRecordStatus"_s,
                         {{u"outputActive"_s, true}, {u"outputPaused"_s, true}, {u"outputDuration"_s, 1200}});
        event(u"RecordStateChanged"_s,
              {{u"outputActive"_s, true}, {u"outputState"_s, u"OBS_WEBSOCKET_OUTPUT_PAUSED"_s}});
        event(u"CurrentProgramSceneChanged"_s, {{u"sceneName"_s, u"Break"_s}});
        event(u"VirtualcamStateChanged"_s, {{u"outputActive"_s, true}});
        event(u"InputMuteStateChanged"_s, {{u"inputName"_s, u"Mic"_s}, {u"inputMuted"_s, true}});
        event(u"ReplayBufferStateChanged"_s, {{u"outputActive"_s, true}});
        event(u"ReplayBufferSaved"_s, {{u"savedReplayPath"_s, u"C:/Replay.mp4"_s}});
        QTRY_COMPARE(obs.recording()[u"duration"_s].toInt(), 1200);
        QVERIFY(obs.recording()[u"paused"_s].toBool() && obs.virtualCam() && obs.replayBuffer()[u"active"_s].toBool());
        QCOMPARE(obs.scene(), u"Break"_s);
        QCOMPARE(obs.microphone(), named(u"Mic"_s, true));
        QCOMPARE(saved.first().first().toString(), u"C:/Replay.mp4"_s);
    }

    void aRecordingEndsOnce()
    {
        m_answers.insert(u"GetRecordStatus"_s, {{u"outputActive"_s, true}, {u"outputDuration"_s, 4716}});
        ObsStudio obs;
        join(obs);
        QTRY_VERIFY(obs.recording()[u"active"_s].toBool() && m_requests.size() >= 9);
        QList<bool> active;
        connect(&obs, &ObsStudio::obsChanged, &obs, [&] { active.append(obs.recording()[u"active"_s].toBool()); });
        // OBS reports the recording as inactive while it is paused
        event(u"RecordStateChanged"_s,
              {{u"outputActive"_s, false}, {u"outputState"_s, u"OBS_WEBSOCKET_OUTPUT_PAUSED"_s}});
        QTRY_VERIFY(!active.isEmpty());
        QVERIFY(!active.contains(false));
        QTest::qWait(50);
        active.clear();
        // OBS still reports an active recording until the file is finished
        for (const QString &output : {u"OBS_WEBSOCKET_OUTPUT_STOPPING"_s, u"OBS_WEBSOCKET_OUTPUT_STOPPED"_s})
            event(u"RecordStateChanged"_s, {{u"outputActive"_s, false}, {u"outputState"_s, output}});
        QTRY_VERIFY(!active.isEmpty());
        QTest::qWait(1200);
        QCOMPARE(active, QList<bool>{false});
        QCOMPARE(obs.recording()[u"duration"_s].toInt(), 0);
    }

    void controlsAskObs()
    {
        ObsStudio obs;
        join(obs);
        QTRY_VERIFY(m_requests.size() >= 9);
        m_requests.clear();
        obs.toggleRecord();
        obs.toggleStudioMode();
        obs.showScene(u"Break"_s);
        obs.toggleMicrophone();
        QTRY_COMPARE(m_requests.size(), 4);
        QCOMPARE(m_requests[0], std::pair(u"ToggleRecord"_s, QJsonObject()));
        QCOMPARE(m_requests[1], std::pair(u"SetStudioModeEnabled"_s, QJsonObject{{u"studioModeEnabled"_s, true}}));
        QCOMPARE(m_requests[2], std::pair(u"SetCurrentProgramScene"_s, QJsonObject{{u"sceneName"_s, u"Break"_s}}));
        QCOMPARE(m_requests[3], std::pair(u"ToggleInputMute"_s, QJsonObject{{u"inputName"_s, u"Mic"_s}}));
    }

    void thePasswordAnswersObs()
    {
        m_password = u"secret"_s;
        ObsStudio right, wrong;
        join(right, m_password);
        join(wrong, u"other"_s);
        QTRY_VERIFY(right.connected());
        QTRY_COMPARE(wrong.error(), u"OBS refused the password."_s);
        QVERIFY(!wrong.connected() && right.error().isEmpty());
        // The example from the documentation of obs-websocket
        QCOMPARE(ObsConnection::authentication(u"supersecretpassword"_s,
                                               u"lM1GncleQOaCu9lT1yeUZhFYnqhsLLP1G5lAGo3ixaI="_s,
                                               u"+IxH4CnCiqpX1rM9scsNynZzbOe4KhDeYcTNS3PDaeY="_s),
                 u"1Ct943GAT+6YQUUX47Ia/ncufilbe6+oD6lY+5kaCu4="_s);
    }

    void itConnectsAgainOnceObsIsBack()
    {
        ObsStudio first, second;
        join(first);
        join(second);
        QTRY_VERIFY(first.connected() && second.connected());
        QCOMPARE(m_server->clients.size(), 1);
        const int port = m_server->port();
        m_server.reset();
        QTRY_VERIFY(!first.connected());
        QCOMPARE(first.scene(), QString());
        startServer(port);
        QTRY_VERIFY_WITH_TIMEOUT(first.connected() && second.connected(), 7000);
    }

private:
    void startServer(int port)
    {
        const auto greet = [this](QWebSocket *client) {
            QJsonObject hello{{u"rpcVersion"_s, 1}};
            if (!m_password.isEmpty())
                hello.insert(u"authentication"_s, QJsonObject{{u"salt"_s, SALT}, {u"challenge"_s, CHALLENGE}});
            send(client, 0, hello);
        };
        m_server = std::make_unique<testkit::FakeServer>(
            [this](QWebSocket *client, const QString &text) {
                const QJsonObject message = QJsonDocument::fromJson(text.toUtf8()).object();
                const QJsonObject data = message[u"d"_s].toObject();
                if (message[u"op"_s].toInt() == 1) {
                    if (!m_password.isEmpty()
                        && data[u"authentication"_s].toString()
                               != ObsConnection::authentication(m_password, SALT, CHALLENGE))
                        client->close(QWebSocketProtocol::CloseCode(4009), u"Authentication failed."_s);
                    else
                        send(client, 2, {});
                    return;
                }
                const QString type = data[u"requestType"_s].toString();
                m_requests.append({type, data[u"requestData"_s].toObject()});
                send(client, 7,
                     {{u"requestType"_s, type},
                      {u"requestId"_s, data[u"requestId"_s]},
                      {u"responseData"_s, m_answers.value(type)}});
            },
            greet, port);
    }
    static void send(QWebSocket *client, int operation, const QJsonObject &data)
    {
        testkit::FakeServer::send(client, {{u"op"_s, operation}, {u"d"_s, data}});
    }
    void event(const QString &type, const QJsonObject &data)
    {
        m_server->sendAll({{u"op"_s, 5}, {u"d"_s, QJsonObject{{u"eventType"_s, type}, {u"eventData"_s, data}}}});
    }
    void join(ObsStudio &obs, const QString &password = {})
    {
        // On Windows it takes 2 seconds until a connection to ::1 is refused, and localhost tries it first
        obs.setProperty("host", u"127.0.0.1"_s);
        obs.setProperty("port", m_server->port());
        obs.setProperty("password", password);
    }

    QString m_password;
    QHash<QString, QJsonObject> m_answers;
    QList<std::pair<QString, QJsonObject>> m_requests;
    std::unique_ptr<testkit::FakeServer> m_server;
};

YASB_TEST(TestObs)
#include "tst_obs.moc"
