#include "services/glazewm/glazewm_client.h"

#include <QJsonDocument>

namespace {

constexpr int RETRY_INTERVAL = 4000;
// QWebSocket has no timeout, so it would wait forever if the server doesn't respond
constexpr int CONNECT_TIMEOUT = 10'000;
// GlazeWM sends several events for a single change
constexpr int ASK_DELAY = 16;

} // namespace

GlazewmClient::GlazewmClient(const Key &key)
    : m_url(key.server)
    , m_events(key.events)
    , m_question(key.question)
{
    // GlazeWM only listens on 127.0.0.1. With localhost, ::1 is tried first, and it takes Windows 2 seconds to refuse
    // that.
    if (m_url.host() == u"localhost"_s)
        m_url.setHost(u"127.0.0.1"_s);
    m_retry.setInterval(RETRY_INTERVAL);
    connect(&m_retry, &QTimer::timeout, this, &GlazewmClient::connectToServer);
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(CONNECT_TIMEOUT);
    connect(&m_timeout, &QTimer::timeout, &m_socket, &QWebSocket::abort);
    m_ask.setSingleShot(true);
    m_ask.setInterval(ASK_DELAY);
    connect(&m_ask, &QTimer::timeout, this, [this] { m_socket.sendTextMessage(m_question); });
    connect(&m_socket, &QWebSocket::stateChanged, this, &GlazewmClient::stateChanged);
    connect(&m_socket, &QWebSocket::errorOccurred, this, &GlazewmClient::failed);
    connect(&m_socket, &QWebSocket::textMessageReceived, this, &GlazewmClient::read);
    connectToServer();
}

GlazewmClient::~GlazewmClient()
{
    m_socket.disconnect(this);
    m_socket.abort();
}

void GlazewmClient::command(const QString &command)
{
    if (isConnected())
        m_socket.sendTextMessage(u"command "_s + command);
}

void GlazewmClient::connectToServer()
{
    if (m_socket.state() != QAbstractSocket::UnconnectedState)
        return;
    // Start this before open(), which can fail immediately
    m_timeout.start();
    m_socket.open(m_url);
}

void GlazewmClient::stateChanged(QAbstractSocket::SocketState state)
{
    if (state == QAbstractSocket::ConnectedState) {
        qInfo().noquote() << "Connected to GlazeWM at" << m_url.toString();
        m_timeout.stop();
        m_retry.stop();
        m_socket.sendTextMessage(u"sub -e "_s + m_events);
        m_socket.sendTextMessage(m_question);
    } else {
        m_ask.stop();
        m_answer.reset();
        if (state == QAbstractSocket::UnconnectedState) {
            m_timeout.stop();
            m_retry.start();
        }
    }
    emit connectionChanged();
}

void GlazewmClient::failed(QAbstractSocket::SocketError error)
{
    if (error == QAbstractSocket::RemoteHostClosedError)
        qInfo() << "GlazeWM closed the connection, YASB connects again once it runs";
    else if (error != QAbstractSocket::ConnectionRefusedError)
        qWarning().noquote() << "Could not reach GlazeWM:" << m_socket.errorString();
    m_retry.start();
}

void GlazewmClient::read(const QString &message)
{
    const QJsonObject response = QJsonDocument::fromJson(message.toUtf8()).object();
    const QString type = response[u"messageType"_s].toString();
    if (type == u"event_subscription"_s) {
        if (!m_ask.isActive())
            m_ask.start();
    } else if (type != u"client_response"_s) {
        qWarning().noquote() << "GlazeWM sent a message YASB could not read:"
                             << message.first(qMin(message.size(), 200));
    } else if (!response[u"success"_s].toBool(true)) {
        qWarning().noquote() << "GlazeWM refused a request:" << response[u"error"_s].toString();
    } else if (response[u"clientMessage"_s].toString() == m_question) {
        m_answer = response[u"data"_s].toObject();
        emit answered();
    }
}
