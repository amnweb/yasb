#include "services/obs/obs_studio.h"

#include "services/common/shared.h"

ObsStudio::ObsStudio(QObject *parent)
    : QObject(parent)
{
    // QML sets the server after it has created this object
    m_join.setSingleShot(true);
    connect(&m_join, &QTimer::timeout, this, &ObsStudio::join);
    connect(this, &ObsStudio::settingsChanged, &m_join, [this] { m_join.start(0); });
    m_join.start(0);
}

void ObsStudio::join()
{
    if (m_connection != nullptr)
        m_connection->disconnect(this);
    m_connection = sharedFor<ObsConnection>(ObsConnection::Key{m_host, m_port, m_password});
    connect(m_connection.get(), &ObsConnection::changed, this, &ObsStudio::obsChanged);
    connect(m_connection.get(), &ObsConnection::replaySaved, this, &ObsStudio::replaySaved);
    emit obsChanged();
}

const ObsState &ObsStudio::state() const
{
    static const ObsState idle;
    return m_connection != nullptr ? m_connection->state() : idle;
}

void ObsStudio::request(const QString &type, const QJsonObject &data)
{
    if (m_connection != nullptr)
        m_connection->request(type, data);
}

void ObsStudio::toggleStudioMode()
{
    request(u"SetStudioModeEnabled"_s, {{u"studioModeEnabled"_s, !studioMode()}});
}

void ObsStudio::showScene(const QString &name)
{
    request(u"SetCurrentProgramScene"_s, {{u"sceneName"_s, name}});
}

void ObsStudio::toggleMute(const QVariantMap &input)
{
    if (const QString name = input[u"name"_s].toString(); !name.isEmpty())
        request(u"ToggleInputMute"_s, {{u"inputName"_s, name}});
}

void ObsStudio::refresh()
{
    if (m_connection != nullptr)
        m_connection->askAvailable();
}
