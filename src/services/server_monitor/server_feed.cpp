#include "services/server_monitor/server_feed.h"

#include "core/background.h"
#include "services/common/http.h"
#include "win/shell/toast.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Networking.Connectivity.h>

namespace {

// Wait until the bars have loaded, because the start of YASB would increase the first response times
constexpr int FIRST_CHECK = 1000;

// Whether the PC itself has no network connection
bool isDisconnected()
{
    using namespace winrt::Windows::Networking::Connectivity;
    for (const ConnectionProfile &profile : NetworkInformation::GetConnectionProfiles()) {
        if (profile.GetNetworkConnectivityLevel() != NetworkConnectivityLevel::None)
            return false;
    }
    return true;
}

QVariant orNull(std::optional<int> value)
{
    return value ? QVariant(*value) : QVariant::fromValue(nullptr);
}

} // namespace

ServerFeed::ServerFeed(const Key &key)
    : m_key(key)
{
    m_next.setSingleShot(true);
    connect(&m_next, &QTimer::timeout, this, &ServerFeed::checkAll);
    m_next.start(FIRST_CHECK);
}

ServerFeed::~ServerFeed()
{
    for (ServerCheck *check : std::as_const(m_running))
        check->deleteLater();
}

QVariantList ServerFeed::results() const
{
    QVariantList results;
    for (const Server &server : m_key.servers) {
        const auto status = m_statuses.constFind(server.url);
        if (status == m_statuses.constEnd())
            continue;
        results.append(QVariantMap{{u"name"_s, server.name},
                                   {u"url"_s, server.url},
                                   {u"status"_s, status->online ? u"Online"_s : u"Offline"_s},
                                   {u"response_time"_s, orNull(status->responseTime)},
                                   {u"response_code"_s, orNull(status->responseCode)},
                                   {u"ssl"_s, orNull(status->sslDays)},
                                   {u"saved"_s, server.saved}});
    }
    return results;
}

void ServerFeed::continueFrom(const ServerFeed &other)
{
    if (isLoading())
        return;
    m_statuses = other.m_statuses;
    m_updated = other.m_updated;
    std::vector<Server> rest;
    std::ranges::copy_if(m_key.servers, std::back_inserter(rest),
                         [this](const Server &server) { return !m_statuses.contains(server.url); });
    if (rest.empty())
        m_next.start(std::chrono::seconds(m_key.interval));
    else
        check(rest);
}

void ServerFeed::check(const std::vector<Server> &servers)
{
    if (isLoading())
        return;
    m_next.stop();
    m_checked.clear();
    // Several servers can have the same address
    for (const Server &server : servers) {
        if (m_running.contains(server.url))
            continue;
        auto *check = new ServerCheck(server.url, m_key.options);
        check->moveToThread(http::thread());
        m_running.insert(server.url, check);
        connect(check, &ServerCheck::finished, this, [this, check, url = server.url](const ServerStatus &status) {
            check->deleteLater();
            m_checked.insert(url, status);
            m_running.remove(url);
            if (m_running.isEmpty())
                finish();
        });
        QMetaObject::invokeMethod(check, &ServerCheck::start, Qt::QueuedConnection);
    }
    emit changed();
}

void ServerFeed::finish()
{
    m_statuses.insert(m_checked);
    m_updated = QDateTime::currentDateTime();
    m_next.start(std::chrono::seconds(m_key.interval));
    const bool noneAnswered = std::ranges::none_of(
        m_checked, [](const ServerStatus &status) { return status.responseCode.has_value(); });
    if (m_key.notifyOffline && noneAnswered) {
        background::run(
            this, isDisconnected, [this](bool disconnected, const QString &) { notify(disconnected); },
            u"Could not read whether the PC has a network"_s);
    } else {
        notify(false);
    }
    emit changed();
}

QStringList ServerFeed::warnings(const Key &key, const QList<ServerStatus> &checked, bool disconnected)
{
    QStringList warnings;
    const auto offline = std::ranges::count(checked, false, &ServerStatus::online);
    if (key.notifyOffline && offline > 0 && !disconnected)
        warnings.append(u"%1 server(s) are offline"_s.arg(offline));
    const auto endsSoon = [&](const ServerStatus &status) {
        return status.sslDays && *status.sslDays < key.sslWarning;
    };
    if (key.notifySsl && std::ranges::any_of(checked, endsSoon))
        warnings.append(u"Some servers have SSL certificates expiring soon"_s);
    return warnings;
}

void ServerFeed::notify(bool disconnected)
{
    QList<ServerStatus> checked;
    for (const Server &server : m_key.servers) {
        if (m_checked.contains(server.url))
            checked.append(m_checked.value(server.url));
    }
    for (const QString &warning : warnings(m_key, checked, disconnected))
        win::showToast({u"Server Monitor"_s, warning});
}
