#pragma once

#include "services/common/poller.h"
#include "services/network_traffic/network_usage.h"

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

struct TrafficReading
{
    // Empty if there is no connection
    std::optional<ConnectionKey> key;
    QVariantMap data;
    QString error;
};

// The traffic of an adapter, shared by all widgets that show it. "auto" is the adapter Windows uses for the internet.
class TrafficSampler : public QObject
{
    Q_OBJECT

public:
    using Show = std::function<void(const TrafficReading &)>;

    static TrafficSampler &instance(const QString &adapter);
    static QVariantMap noData();
    static QVariantMap noHistory();

    void join(QObject *user, int interval, const Show &show);
    void leave(QObject *user) { m_poller.leave(user); }
    void setInterval(QObject *user, int interval) { m_poller.setInterval(user, interval); }

    const QVariantMap &history() const { return m_history; }
    // Resets the session totals to 0
    void reset();
    void refreshHistory();

Q_SIGNALS:
    void historyChanged();

private:
    // The data the thread needs between two readings. It is kept while no widget is visible.
    struct State;

    explicit TrafficSampler(const QString &adapter);
    void follow(const TrafficReading &reading);
    void requestHistory();
    void setHistory(const QVariantMap &history);

    std::shared_ptr<State> m_state;
    Poller<TrafficReading> m_poller;
    QVariantMap m_history = noHistory();
    // The connection and date of the history
    std::optional<std::pair<ConnectionKey, QDate>> m_historyKey;
    bool m_historyPending = false;
    std::chrono::steady_clock::time_point m_nextHistory;
};

// The current speed and session totals of a connection, and the usage of the last 30 days recorded by Windows
class NetworkTrafficMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // {connected, available, internetAvailable, profileName, adapterName, ipAddress, isWifi, interfaces, uploadRate,
    // downloadRate, sessionUploaded, sessionDownloaded, sessionSeconds}
    Q_PROPERTY(QVariantMap data READ data NOTIFY dataChanged)
    // {daily: [{stamp, downloaded, uploaded}], hourly: same as daily, updatedAt, loading}
    Q_PROPERTY(QVariantMap history READ history NOTIFY historyChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    // The name of an adapter such as Ethernet or Wi-Fi, or auto for the adapter Windows uses for the internet
    Q_PROPERTY(QString interfaceName READ interfaceName WRITE setInterfaceName NOTIFY settingsChanged)
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY settingsChanged)

public:
    explicit NetworkTrafficMonitor(QObject *parent = nullptr);

    QVariantMap data() const { return m_data; }
    QVariantMap history() const;
    QString error() const { return m_error; }
    bool loading() const { return m_loading; }
    QString interfaceName() const { return m_interface; }
    void setInterfaceName(const QString &name);
    int updateInterval() const { return m_interval; }
    void setUpdateInterval(int interval);

    // Resets the session totals
    Q_INVOKABLE void reset();
    // Loads the history again
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void dataChanged();
    void historyChanged();
    void settingsChanged();
    void stateChanged();

private:
    void join();
    void show(const TrafficReading &reading);
    bool connected() const { return m_data.value(u"connected"_s).toBool(); }

    QString m_interface = u"auto"_s;
    int m_interval = 1000;
    QVariantMap m_data = TrafficSampler::noData();
    QString m_error;
    bool m_loading = true;
    // Delays the first request until QML has set the properties
    TrafficSampler *m_sampler = nullptr;
};
