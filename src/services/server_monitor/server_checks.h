#pragma once

#include "services/server_monitor/server_feed.h"

#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// Checks the servers from the settings of a widget and those added in its popup. Widgets with the same settings share
// the results.
class ServerChecks : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // [{name, url, status (Online or Offline), response_time (ms), response_code, ssl (days), saved}]. Unknown values
    // are null.
    Q_PROPERTY(QVariantList results READ results NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    // Whether there is at least one server
    Q_PROPERTY(bool configured READ configured NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QDateTime updated READ updated NOTIFY changed)

public:
    explicit ServerChecks(QObject *parent = nullptr);

    QVariantList results() const { return m_feed != nullptr ? m_feed->results() : QVariantList(); }
    bool loading() const { return m_feed != nullptr && m_feed->isLoading(); }
    bool configured() const { return m_feed != nullptr; }
    // Always empty, because a server that can't be checked counts as offline
    QString error() const { return {}; }
    QDateTime updated() const { return m_feed != nullptr ? m_feed->updated() : QDateTime(); }

    // servers contains addresses or {url, name}. timeout and interval are in seconds, sslWarning is in days.
    Q_INVOKABLE void configure(const QVariantList &servers, bool sslVerify, bool sslCheck, int timeout, int interval,
                               int sslWarning, bool notifyOffline, bool notifySsl);
    // Changes a server that was added in the popup, or adds a new one
    Q_INVOKABLE void saveServer(const QString &oldUrl, const QString &oldName, const QString &url, const QString &name);
    Q_INVOKABLE void removeServer(const QString &url, const QString &name);
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();

private:
    void join(bool keepResults);

    // The settings without the servers added in the popup
    std::optional<ServerFeed::Key> m_settings;
    ServerFeed::Key m_joined;
    std::shared_ptr<ServerFeed> m_feed;
};
