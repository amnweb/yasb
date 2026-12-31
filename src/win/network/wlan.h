#pragma once

#include "win/windows.h"

#include <QHash>
#include <QList>
#include <QString>

#include <wlanapi.h>

#include <functional>

namespace win {

// An available network
struct WifiNetwork
{
    // Empty for hidden networks
    QString ssid;
    // In percent
    int quality = 0;
    bool secured = false;
    bool connected = false;
    // The name of the saved profile, or an empty string
    QString profile;
    // Whether Windows connects automatically
    bool autoConnect = false;

    bool operator==(const WifiNetwork &) const = default;
};

// The WLAN API of Windows. The connection is opened when it is needed. Calls can block, and only one thread may use
// this at a time.
class Wlan
{
public:
    // Called on a thread of Windows. data is only valid during the call.
    using Notified = std::function<void(const WLAN_NOTIFICATION_DATA &data)>;

    // sources contains WLAN_NOTIFICATION_SOURCE_ values
    Wlan(DWORD sources, Notified notified);
    ~Wlan();
    Q_DISABLE_COPY_MOVE(Wlan)

    // Returns whether the service is available
    bool open();
    void close();
    // Whether the registration for notifications was successful. For signal changes, it requires location access.
    bool notifying() const { return m_notifying; }

    // The signal quality of every connected adapter in percent, by its ID. Requires location access.
    QHash<QString, int> connectedQualities();

    enum class Scan { Started, AccessDenied, AdapterOff, NoAdapter, Failed };
    // Starts a scan on every adapter. Most adapters send a notification when it has finished, but not all.
    Scan scan();
    // The networks found by the last scan, without duplicates. Requires location access.
    QList<WifiNetwork> networks();
    void forget(const QString &profile);
    void setAutoConnect(const QString &profile, bool autoConnect);

private:
    QList<GUID> interfaces() const;
    QList<WLAN_AVAILABLE_NETWORK> available(const GUID &adapter) const;
    QString profileXml(const GUID &adapter, const QString &profile) const;

    HANDLE m_handle = nullptr;
    DWORD m_sources;
    Notified m_notified;
    bool m_notifying = false;
};

} // namespace win
