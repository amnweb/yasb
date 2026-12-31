#include "services/network_traffic/network_usage.h"

#include "core/background.h"
#include "services/network/network_connection.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

#include <chrono>

using namespace winrt::Windows::Networking::Connectivity;

namespace {

constexpr qint64 HOUR = 3600, DAY = 24 * HOUR;

winrt::Windows::Foundation::DateTime toWinRt(const QDateTime &time)
{
    return winrt::clock::from_sys(time.toStdSysMilliseconds());
}

QVariantList ask(const ConnectionProfile &profile, const UsageQuery &query)
{
    if (query.start >= query.end)
        return {};
    const DataUsageGranularity granularity = query.step == UsageQuery::Hours  ? DataUsageGranularity::PerHour
                                             : query.step == UsageQuery::Days ? DataUsageGranularity::PerDay
                                                                              : DataUsageGranularity::Total;
    const auto operation = profile.GetNetworkUsageAsync(toWinRt(query.start), toWinRt(query.end), granularity,
                                                        {TriStates::DoNotCare, TriStates::DoNotCare});
    if (operation.wait_for(std::chrono::seconds(5)) == winrt::Windows::Foundation::AsyncStatus::Started) {
        operation.Cancel();
        throw background::Failure{u"Windows took too long to give the network usage."_s};
    }
    QVariantList usage;
    QDateTime time = query.start;
    for (const NetworkUsage &part : operation.GetResults()) {
        usage.append(QVariantMap{{u"stamp"_s, time.toMSecsSinceEpoch()},
                                 {u"downloaded"_s, part.BytesReceived()},
                                 {u"uploaded"_s, part.BytesSent()}});
        time = time.addSecs(query.step == UsageQuery::Hours ? HOUR : DAY);
    }
    return usage;
}

} // namespace

TrafficSession::Totals TrafficSession::sample(const ConnectionKey &key,
                                              const std::optional<win::NetworkAdapter> &adapter, double now, bool reset)
{
    if (key != m_key || reset) {
        m_key = key;
        m_started = now;
        m_uploaded = m_downloaded = 0;
        m_previous.reset();
    }
    Totals totals;
    const bool connected = adapter && adapter->connected;
    if (connected && m_previous) {
        // The counters start at 0 again when the adapter is restarted
        const quint64 sent = adapter->uploaded - std::min(m_previous->uploaded, adapter->uploaded);
        const quint64 received = adapter->downloaded - std::min(m_previous->downloaded, adapter->downloaded);
        m_uploaded += sent;
        m_downloaded += received;
        if (const double elapsed = now - m_previous->time; elapsed > 0) {
            totals.uploadRate = double(sent) / elapsed;
            totals.downloadRate = double(received) / elapsed;
        }
    }
    m_previous = connected ? std::optional(Sample{now, adapter->uploaded, adapter->downloaded}) : std::nullopt;
    totals.uploaded = m_uploaded;
    totals.downloaded = m_downloaded;
    totals.seconds = int(now - m_started);
    return totals;
}

QList<UsageQuery> dailyQueries(QDate today, const QTimeZone &zone)
{
    const auto midnight = [&](int daysAgo) { return today.addDays(-daysAgo).startOfDay(zone).toUTC(); };
    QList<UsageQuery> queries;
    QDateTime start = midnight(29);
    for (int daysAgo = 29; daysAgo > 0; --daysAgo) {
        const QDateTime day = midnight(daysAgo), next = midnight(daysAgo - 1);
        if (day.secsTo(next) == DAY)
            continue;
        if (start < day)
            queries.append({start, day, UsageQuery::Days});
        queries.append({day, next, UsageQuery::Total});
        start = next;
    }
    if (const QDateTime end = midnight(0); start < end)
        queries.append({start, end, UsageQuery::Days});
    return queries;
}

QVariantMap readUsage(const ConnectionKey &key, QDate today)
{
    const ConnectionProfile profile = connectionProfile(key.first);
    if (profile == nullptr || std::wstring_view(profile.ProfileName()) != key.second.toStdWString())
        return {};
    const QDateTime now = QDateTime::currentDateTimeUtc(), midnight = today.startOfDay().toUTC();
    QVariantList daily;
    for (const UsageQuery &query : dailyQueries(today, QTimeZone::systemTimeZone()))
        daily.append(ask(profile, query));
    const QVariantList hourly = ask(profile, {midnight, now, UsageQuery::Hours});
    if (!hourly.isEmpty()) {
        quint64 downloaded = 0, uploaded = 0;
        for (const QVariant &hour : hourly) {
            downloaded += hour.toMap().value(u"downloaded"_s).toULongLong();
            uploaded += hour.toMap().value(u"uploaded"_s).toULongLong();
        }
        daily.append(QVariantMap{
            {u"stamp"_s, midnight.toMSecsSinceEpoch()}, {u"downloaded"_s, downloaded}, {u"uploaded"_s, uploaded}});
    }
    return {{u"daily"_s, daily}, {u"hourly"_s, hourly}, {u"updatedAt"_s, now.toMSecsSinceEpoch()}};
}
