#pragma once

#include "services/server_monitor/server.h"

#include <QList>
#include <QObject>

// The servers added in the popup. They are saved in services/server_monitor/servers.json in the AppData folder of YASB.
class SavedServers : public QObject
{
    Q_OBJECT

public:
    static SavedServers &instance();

    const QList<Server> &servers() const { return m_servers; }
    // Replaces old, or adds a new server
    void save(const Server &old, const Server &server);
    void remove(const Server &server);

Q_SIGNALS:
    void changed();

private:
    SavedServers();
    void write();

    QList<Server> m_servers;
};
