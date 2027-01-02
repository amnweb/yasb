#include "services/server_monitor/saved_servers.h"

#include "core/json_file.h"

namespace {
QString file()
{
    return paths::appData(u"services/server_monitor/servers.json"_s);
}
} // namespace

SavedServers &SavedServers::instance()
{
    static SavedServers servers;
    return servers;
}

SavedServers::SavedServers()
{
    for (const QJsonValue &server : readJsonArray(file())) {
        if (const QString url = server[u"url"_s].toString(); !url.trimmed().isEmpty())
            m_servers.append(Server::from(server[u"name"_s].toString(), url, true, true));
    }
}

void SavedServers::save(const Server &old, const Server &server)
{
    if (m_servers.contains(old))
        m_servers.replace(m_servers.indexOf(old), server);
    else
        m_servers.append(server);
    write();
}

void SavedServers::remove(const Server &server)
{
    m_servers.removeAll(server);
    write();
}

void SavedServers::write()
{
    QJsonArray servers;
    for (const Server &server : std::as_const(m_servers))
        servers.append(QJsonObject{{u"name"_s, server.name}, {u"url"_s, server.url}});
    writeJson(file(), QJsonDocument(servers));
    emit changed();
}
