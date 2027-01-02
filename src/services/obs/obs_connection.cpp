#include "services/obs/obs_connection.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>

namespace {

constexpr int RETRY_DELAY = 5000;
constexpr int TIMES_INTERVAL = 1000;
constexpr int RPC_VERSION = 1;
// Events for scenes, inputs, outputs and studio mode
constexpr int EVENTS = (1 << 2) | (1 << 3) | (1 << 6) | (1 << 10);
// The close code of OBS for a wrong password
constexpr int AUTHENTICATION_FAILED = 4009;

enum Operation { Hello = 0, Identify = 1, Identified = 2, Event = 5, Request = 6, Response = 7 };

QByteArray hash(const QString &text)
{
    return QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toBase64();
}

// OBS still reports an active recording while it finishes the file, so use the state of the event
bool hasEnded(const QString &output)
{
    return output == u"OBS_WEBSOCKET_OUTPUT_STOPPING"_s || output == u"OBS_WEBSOCKET_OUTPUT_STOPPED"_s;
}

// Returns the first of these inputs that exists in OBS
QString inputOf(const QJsonObject &data, const QStringList &keys)
{
    for (const QString &key : keys) {
        if (const QString name = data[key].toString(); !name.isEmpty())
            return name;
    }
    return {};
}

} // namespace

ObsState::ObsState()
    : recording{{u"active"_s, false}, {u"paused"_s, false}, {u"duration"_s, 0}}
    , streaming{{u"active"_s, false},   {u"reconnecting"_s, false}, {u"duration"_s, 0},
                {u"congestion"_s, 0.0}, {u"skippedFrames"_s, 0},    {u"totalFrames"_s, 0}}
    , replayBuffer{{u"available"_s, false}, {u"active"_s, false}}
    , microphone{{u"name"_s, QString()}, {u"muted"_s, false}}
    , desktopAudio(microphone)
{
}

ObsConnection::ObsConnection(const Key &key)
    : m_key(key)
{
    // OBS runs on this PC or in the local network. Without this, Qt looks up the system proxy on the GUI thread, which
    // can block.
    m_socket.setProxy(QNetworkProxy::NoProxy);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        if (m_socket.state() == QAbstractSocket::UnconnectedState)
            m_socket.open(QUrl(u"ws://%1:%2"_s.arg(m_key.host).arg(m_key.port)));
    });
    m_times.setInterval(TIMES_INTERVAL);
    connect(&m_times, &QTimer::timeout, this, [this] {
        if (m_state.recording[u"active"_s].toBool())
            request(u"GetRecordStatus"_s);
        if (m_state.streaming[u"active"_s].toBool())
            request(u"GetStreamStatus"_s);
    });
    connect(&m_socket, &QWebSocket::textMessageReceived, this, &ObsConnection::read);
    connect(&m_socket, &QWebSocket::disconnected, this, &ObsConnection::lost);
    connect(&m_socket, &QWebSocket::errorOccurred, this, &ObsConnection::lost);
    m_retry.start(0);
}

ObsConnection::~ObsConnection()
{
    m_socket.disconnect(this);
    m_socket.abort();
}

QString ObsConnection::authentication(const QString &password, const QString &salt, const QString &challenge)
{
    return QString::fromLatin1(hash(QString::fromLatin1(hash(password + salt)) + challenge));
}

void ObsConnection::send(int operation, const QJsonObject &data)
{
    const QJsonObject message{{u"op"_s, operation}, {u"d"_s, data}};
    m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
}

void ObsConnection::request(const QString &type, const QJsonObject &data, const QString &id)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    QJsonObject request{{u"requestType"_s, type},
                        {u"requestId"_s, id.isEmpty() ? QUuid::createUuid().toString(QUuid::Id128) : id}};
    if (!data.isEmpty())
        request.insert(u"requestData"_s, data);
    send(Request, request);
}

void ObsConnection::askAvailable()
{
    request(u"GetReplayBufferStatus"_s);
    request(u"GetSpecialInputs"_s);
}

void ObsConnection::lost()
{
    // Called when a socket error occurs and when the connection is closed
    const QString error = int(m_socket.closeCode()) == AUTHENTICATION_FAILED ? u"OBS refused the password."_s
                                                                             : QString();
    m_times.stop();
    // Start the timer before calling abort(), because abort() can call this function again
    if (!m_retry.isActive())
        m_retry.start(RETRY_DELAY);
    const bool changes = m_connected || error != m_error;
    m_connected = false;
    m_error = error;
    m_state = {};
    m_socket.abort();
    if (changes)
        emit changed();
}

void ObsConnection::read(const QString &text)
{
    const QJsonObject message = QJsonDocument::fromJson(text.toUtf8()).object();
    const QJsonObject data = message[u"d"_s].toObject();
    switch (message[u"op"_s].toInt(-1)) {
    case Hello:
        greeted(data);
        break;
    case Identified:
        identified();
        break;
    case Event:
        apply(data[u"eventType"_s].toString(), data[u"eventData"_s].toObject());
        break;
    case Response: {
        QJsonObject answer = data[u"responseData"_s].toObject();
        // The response doesn't contain the name of the input, so use the request ID
        if (data[u"requestType"_s].toString() == u"GetInputMute"_s)
            answer.insert(u"inputName"_s, data[u"requestId"_s]);
        apply(data[u"requestType"_s].toString(), answer);
        break;
    }
    case -1:
        qWarning().noquote() << "OBS sent a message YASB could not read:" << text.first(qMin(text.size(), 200));
        break;
    default:
        break;
    }
}

void ObsConnection::greeted(const QJsonObject &hello)
{
    QJsonObject identify{{u"rpcVersion"_s, RPC_VERSION}, {u"eventSubscriptions"_s, EVENTS}};
    if (const QJsonObject asked = hello[u"authentication"_s].toObject(); !asked.isEmpty())
        identify.insert(u"authentication"_s,
                        authentication(m_key.password, asked[u"salt"_s].toString(), asked[u"challenge"_s].toString()));
    send(Identify, identify);
}

void ObsConnection::identified()
{
    m_connected = true;
    m_error.clear();
    emit changed();
    for (const QString &type : {u"GetRecordStatus"_s, u"GetStreamStatus"_s, u"GetVirtualCamStatus"_s,
                                u"GetStudioModeEnabled"_s, u"GetSceneList"_s})
        request(type);
    askAvailable();
}

void ObsConnection::apply(const QString &type, const QJsonObject &data)
{
    ObsState state = m_state;
    const bool active = data[u"outputActive"_s].toBool();
    const QString output = data[u"outputState"_s].toString();
    const int duration = data[u"outputDuration"_s].toInt();
    if (type == u"RecordStateChanged"_s) {
        if (hasEnded(output)) {
            state.recording = ObsState().recording;
        } else {
            // The event for a pause reports that the recording isn't active. Only the response to a request can tell
            // that it was stopped.
            state.recording[u"active"_s] = active || state.recording[u"active"_s].toBool();
            state.recording[u"paused"_s] = output == u"OBS_WEBSOCKET_OUTPUT_PAUSED"_s;
            request(u"GetRecordStatus"_s);
        }
    } else if (type == u"GetRecordStatus"_s) {
        state.recording = {
            {u"active"_s, active}, {u"paused"_s, data[u"outputPaused"_s].toBool()}, {u"duration"_s, duration}};
    } else if (type == u"StreamStateChanged"_s) {
        if (hasEnded(output)) {
            state.streaming = ObsState().streaming;
        } else {
            state.streaming[u"active"_s] = active || state.streaming[u"active"_s].toBool();
            state.streaming[u"reconnecting"_s] = output == u"OBS_WEBSOCKET_OUTPUT_RECONNECTING"_s;
            request(u"GetStreamStatus"_s);
        }
    } else if (type == u"GetStreamStatus"_s) {
        state.streaming = {{u"active"_s, active},
                           {u"reconnecting"_s, data[u"outputReconnecting"_s].toBool()},
                           {u"duration"_s, duration},
                           {u"congestion"_s, data[u"outputCongestion"_s].toDouble()},
                           {u"skippedFrames"_s, data[u"outputSkippedFrames"_s].toInt()},
                           {u"totalFrames"_s, data[u"outputTotalFrames"_s].toInt()}};
    } else if (type == u"VirtualcamStateChanged"_s || type == u"GetVirtualCamStatus"_s) {
        state.virtualCam = active;
    } else if (type == u"StudioModeStateChanged"_s || type == u"GetStudioModeEnabled"_s) {
        state.studioMode = data[u"studioModeEnabled"_s].toBool();
    } else if (type == u"ReplayBufferStateChanged"_s || type == u"GetReplayBufferStatus"_s) {
        // OBS returns an error if it is disabled in the settings
        const bool available = type == u"ReplayBufferStateChanged"_s || data.contains(u"outputActive"_s);
        state.replayBuffer = {{u"available"_s, available}, {u"active"_s, active}};
    } else if (type == u"ReplayBufferSaved"_s) {
        emit replaySaved(data[u"savedReplayPath"_s].toString());
    } else if (type == u"CurrentProgramSceneChanged"_s) {
        state.scene = data[u"sceneName"_s].toString();
    } else if (type == u"SceneListChanged"_s) {
        request(u"GetSceneList"_s);
    } else if (type == u"GetSceneList"_s) {
        state.scenes.clear();
        // OBS lists the scenes from bottom to top
        for (const QJsonValue &scene : data[u"scenes"_s].toArray())
            state.scenes.prepend(scene[u"sceneName"_s].toString());
        state.scene = data[u"currentProgramSceneName"_s].toString();
    } else if (type == u"GetSpecialInputs"_s) {
        state.microphone[u"name"_s] = inputOf(data, {u"mic1"_s, u"mic2"_s, u"mic3"_s, u"mic4"_s});
        state.desktopAudio[u"name"_s] = inputOf(data, {u"desktop1"_s, u"desktop2"_s});
        for (const QVariantMap &input : {state.microphone, state.desktopAudio}) {
            if (const QString name = input[u"name"_s].toString(); !name.isEmpty())
                request(u"GetInputMute"_s, {{u"inputName"_s, name}}, name);
        }
    } else if (type == u"GetInputMute"_s || type == u"InputMuteStateChanged"_s) {
        for (QVariantMap *input : {&state.microphone, &state.desktopAudio}) {
            if ((*input)[u"name"_s].toString() == data[u"inputName"_s].toString())
                (*input)[u"muted"_s] = data[u"inputMuted"_s].toBool();
        }
    }

    const bool running = state.recording[u"active"_s].toBool() || state.streaming[u"active"_s].toBool();
    if (!running)
        m_times.stop();
    else if (!m_times.isActive())
        m_times.start();
    if (state != m_state) {
        m_state = state;
        emit changed();
    }
}
