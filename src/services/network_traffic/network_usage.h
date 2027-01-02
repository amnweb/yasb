#pragma once

#include "win/network/network_adapters.h"

#include <QDate>
#include <QList>
#include <QTimeZone>
#include <QVariantMap>

#include <optional>
#include <utility>

// The ID and name of the adapter
using ConnectionKey = std::pair<QString, QString>;

// The traffic of a connection since YASB was started or the totals were reset
class TrafficSession
{
public:
    struct Totals
    {
        // In bytes per second
        double uploadRate = 0;
        double downloadRate = 0;
        // In bytes
        quint64 uploaded = 0;
        quint64 downloaded = 0;
        int seconds = 0;
    };

    // now is in seconds. The totals start at 0 if the connection has changed.
    Totals sample(const ConnectionKey &key, const std::optional<win::NetworkAdapter> &adapter, double now, bool reset);
    // Called after a pause. The next sample doesn't have a rate.
    void pause() { m_previous.reset(); }

private:
    struct Sample
    {
        double time;
        quint64 uploaded;
        quint64 downloaded;
    };

    ConnectionKey m_key;
    double m_started = 0;
    quint64 m_uploaded = 0;
    quint64 m_downloaded = 0;
    std::optional<Sample> m_previous;
};

// A time range for a query of the recorded usage
struct UsageQuery
{
    QDateTime start;
    QDateTime end;
    enum Step { Hours, Days, Total } step;
};
// The queries for the last 29 days before today. Windows uses 24 hours per day, so days with a clock change need their
// own query.
QList<UsageQuery> dailyQueries(QDate today, const QTimeZone &zone);

// Returns {daily, hourly, updatedAt} with lists of [{stamp, downloaded, uploaded}] for the last 30 days and for today.
// Returns nothing if the connection no longer exists. This blocks while it waits for Windows.
QVariantMap readUsage(const ConnectionKey &key, QDate today);
