#include "services/glazewm/glazewm_connection.h"

#include "services/common/shared.h"

GlazewmConnection::GlazewmConnection(const QString &events, const QString &question, QObject *parent)
    : QObject(parent)
    , m_events(events)
    , m_question(question)
{
    // QML sets the server after it has created this object
    m_start.setSingleShot(true);
    connect(&m_start, &QTimer::timeout, this, &GlazewmConnection::start);
    connect(this, &GlazewmConnection::serverUriChanged, &m_start, [this] { m_start.start(0); });
    m_start.start(0);
}

void GlazewmConnection::start()
{
    if (m_client != nullptr)
        m_client->disconnect(this);
    m_client = sharedFor<GlazewmClient>(GlazewmClient::Key{m_serverUri, m_events, m_question});
    connect(m_client.get(), &GlazewmClient::connectionChanged, this, &GlazewmConnection::updateConnected);
    connect(m_client.get(), &GlazewmClient::answered, this, [this] { read(*m_client->answer()); });
    updateConnected();
}

void GlazewmConnection::updateConnected()
{
    // If the bar was reloaded, the shared client already has a response
    read(m_client->answer().value_or(QJsonObject()));
    if (std::exchange(m_connected, m_client->isConnected()) != m_connected)
        emit connectionChanged();
}

void GlazewmConnection::command(const QString &command)
{
    if (m_client != nullptr)
        m_client->command(command);
}
