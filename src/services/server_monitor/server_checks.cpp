#include "services/server_monitor/server_checks.h"

#include "services/common/shared.h"
#include "services/server_monitor/saved_servers.h"

ServerChecks::ServerChecks(QObject *parent)
    : QObject(parent)
{
    connect(&SavedServers::instance(), &SavedServers::changed, this, [this] { join(true); });
}

void ServerChecks::configure(const QVariantList &servers, bool sslVerify, bool sslCheck, int timeout, int interval,
                             int sslWarning, bool notifyOffline, bool notifySsl)
{
    ServerFeed::Key settings{.options = {sslVerify, sslCheck, std::clamp(timeout, 1, 30)},
                             .interval = std::clamp(interval, 10, 36000),
                             .sslWarning = std::clamp(sslWarning, 1, 365),
                             .notifyOffline = notifyOffline,
                             .notifySsl = notifySsl};
    for (const QVariant &server : servers) {
        const QVariantMap entry = server.toMap();
        const QString url = (entry.isEmpty() ? server : entry.value(u"url"_s)).toString();
        if (!url.trimmed().isEmpty())
            settings.servers.push_back(Server::from(entry.value(u"name"_s).toString(), url, sslCheck));
    }
    m_settings = settings;
    join(false);
}

void ServerChecks::join(bool keepResults)
{
    if (!m_settings)
        return;
    ServerFeed::Key key = *m_settings;
    std::ranges::copy(SavedServers::instance().servers(), std::back_inserter(key.servers));
    if (m_feed != nullptr && key == m_joined)
        return;
    const std::shared_ptr<ServerFeed> before = std::exchange(m_feed, nullptr);
    if (before != nullptr)
        before->disconnect(this);
    m_joined = key;
    if (!key.servers.empty()) {
        m_feed = sharedFor<ServerFeed>(key);
        if (keepResults && before != nullptr)
            m_feed->continueFrom(*before);
        connect(m_feed.get(), &ServerFeed::changed, this, &ServerChecks::changed);
    }
    emit changed();
}

void ServerChecks::saveServer(const QString &oldUrl, const QString &oldName, const QString &url, const QString &name)
{
    if (!m_settings || url.trimmed().isEmpty())
        return;
    const QString address = serverUrl(url, m_settings->options.sslCheck);
    SavedServers::instance().save({oldName, oldUrl, true}, Server::from(name, address, true, true));
}

void ServerChecks::removeServer(const QString &url, const QString &name)
{
    SavedServers::instance().remove({name, url, true});
}

void ServerChecks::refresh()
{
    if (m_feed != nullptr)
        m_feed->checkAll();
}
