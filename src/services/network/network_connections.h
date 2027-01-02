#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// The connection Windows uses for the internet
class NetworkConnections : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // {kind: wifi, ethernet, mobile, other or none, name, ssid, mobileType: 5G, LTE, 3G, 2G or empty, adapter,
    // adapterId, ipAddress, connectivity: none, local, constrained or internet, metered, signal: 0 to 100 or -1}
    Q_PROPERTY(QVariantMap primary READ primary NOTIFY primaryChanged)
    // How often to read the signal of mobile connections, and of Wi-Fi without location access, in milliseconds
    Q_PROPERTY(int signalInterval READ signalInterval WRITE setSignalInterval NOTIFY settingsChanged)

public:
    explicit NetworkConnections(QObject *parent = nullptr);

    QVariantMap primary() const;
    int signalInterval() const { return m_signalInterval; }
    void setSignalInterval(int interval);

Q_SIGNALS:
    void primaryChanged();
    void settingsChanged();

private:
    void join();

    int m_signalInterval = 1000;
};
