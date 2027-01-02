#pragma once

#include "core/background.h"
#include "services/network/wifi_network_list.h"
#include "services/network/wifi_service.h"

#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

// The available Wi-Fi networks and the Wi-Fi switch. While watching is set, it scans for networks and keeps the list up
// to date.
class WifiNetworks : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Set while a popup shows the networks
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY settingsChanged)
    Q_PROPERTY(RowModel *networks READ networks CONSTANT)
    // Whether the PC has a Wi-Fi adapter. This is known after the first scan.
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)
    // Whether Wi-Fi is turned on
    Q_PROPERTY(bool enabled READ enabled NOTIFY stateChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(bool connecting READ connecting NOTIFY stateChanged)
    // The SSID of the network that is being connected. Empty for a hidden network.
    Q_PROPERTY(QString connectingTo READ connectingTo NOTIFY stateChanged)
    // Empty or one of: accessDenied (location access is off), scanFailed, radioDenied, connectFailed,
    // invalidCredential, networkNotAvailable, timeout, accessRevoked, unsupportedAuthenticationProtocol
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)

public:
    explicit WifiNetworks(QObject *parent = nullptr);
    explicit WifiNetworks(const WifiService::Make &make, QObject *parent = nullptr);
    ~WifiNetworks() override;

    bool watching() const { return m_watching; }
    void setWatching(bool watching);
    WifiNetworkList *networks() { return &m_networks; }
    bool available() const { return m_available; }
    bool enabled() const { return m_enabled; }
    bool scanning() const { return m_scanning; }
    bool connecting() const { return m_connectingTo.has_value(); }
    QString connectingTo() const { return m_connectingTo.value_or(QString()); }
    QString error() const { return m_error; }

    Q_INVOKABLE void scan();
    // Windows may ask the user for permission the first time
    Q_INVOKABLE void setEnabled(bool enabled);
    // If password is empty, the saved one is used
    Q_INVOKABLE void connectTo(const QString &ssid, const QString &password, bool autoConnect);
    Q_INVOKABLE void connectHidden(const QString &ssid, const QString &password, bool autoConnect);
    Q_INVOKABLE void disconnectNetwork();
    Q_INVOKABLE void forget(const QString &ssid);
    Q_INVOKABLE void setAutoConnect(const QString &ssid, bool autoConnect);

Q_SIGNALS:
    void settingsChanged();
    void stateChanged();
    void scanningChanged();

private:
    // Runs work on the worker thread. All tasks run one after another.
    void ask(std::function<void(WifiService &)> work);
    // Runs work that takes long on a separate thread
    void askApart(std::function<void(WifiService &)> work);
    // Returns a function that runs work on the GUI thread if this object still exists. It can be called from any
    // thread.
    std::function<void(std::function<void(WifiNetworks &)>)> teller();
    void connectNetwork(const QString &ssid, const QString &password, bool autoConnect, bool hidden);
    void readNetworks();
    void afterChange();
    void setScanning(bool scanning);
    void fail(const QString &error);

    void onScanned(win::Wlan::Scan result, const QList<win::WifiNetwork> &networks);
    void onNetworks(const QList<win::WifiNetwork> &networks);
    void onNotification(int code);
    void onSwitched(bool on);

    bool m_watching = false;
    bool m_available = false;
    bool m_enabled = true;
    bool m_scanning = false;
    std::optional<QString> m_connectingTo;
    QString m_error;
    WifiNetworkList m_networks;
    QTimer m_scanTimeout;
    QTimer m_errorShown;
    std::shared_ptr<WifiService> m_service;
    background::Worker m_worker;
};
