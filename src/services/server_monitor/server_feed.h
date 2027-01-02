#pragma once

#include "services/server_monitor/server_check.h"

#include <QDateTime>
#include <QMap>
#include <QTimer>
#include <QVariantList>

#include <vector>

// Checks a list of servers periodically. Shared by all widgets with the same list.
class ServerFeed : public QObject
{
    Q_OBJECT

public:
    struct Key
    {
        std::vector<Server> servers;
        ServerCheckOptions options;
        // In seconds
        int interval = 0;
        // In days
        int sslWarning = 0;
        bool notifyOffline = false;
        bool notifySsl = false;

        auto operator<=>(const Key &) const = default;
    };

    explicit ServerFeed(const Key &key);
    ~ServerFeed() override;

    // [{name, url, status, response_time, response_code, ssl, saved}] for all servers that have been checked
    QVariantList results() const;
    bool isLoading() const { return !m_running.isEmpty(); }
    QDateTime updated() const { return m_updated; }

    void checkAll() { check(m_key.servers); }
    // Copies the results from the feed with the previous list, so that only new servers have to be checked
    void continueFrom(const ServerFeed &other);

    // Returns the texts of the notifications after a check
    static QStringList warnings(const Key &key, const QList<ServerStatus> &checked, bool disconnected);

Q_SIGNALS:
    void changed();

private:
    void check(const std::vector<Server> &servers);
    void finish();
    void notify(bool disconnected);

    const Key m_key;
    // The key is the URL
    QMap<QString, ServerStatus> m_statuses;
    // The running checks, and the results so far
    QMap<QString, ServerCheck *> m_running;
    QMap<QString, ServerStatus> m_checked;
    QDateTime m_updated;
    QTimer m_next;
};
