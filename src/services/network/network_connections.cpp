#include "services/network/network_connections.h"

#include "services/network/connection_watcher.h"

#include <QTimer>

NetworkConnections::NetworkConnections(QObject *parent)
    : QObject(parent)
{
    connect(&ConnectionWatcher::instance(), &ConnectionWatcher::changed, this, &NetworkConnections::primaryChanged);
    // Wait until QML has set the interval
    QTimer::singleShot(0, this, &NetworkConnections::join);
}

void NetworkConnections::join()
{
    ConnectionWatcher::instance().join(this, m_signalInterval);
}

QVariantMap NetworkConnections::primary() const
{
    return ConnectionWatcher::instance().connection().toMap();
}

void NetworkConnections::setSignalInterval(int interval)
{
    interval = std::clamp(interval, 500, 60'000);
    if (interval == m_signalInterval)
        return;
    m_signalInterval = interval;
    emit settingsChanged();
    join();
}
