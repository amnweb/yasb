#pragma once

#include <QString>
#include <QVariantMap>

#include <optional>

#include <winrt/Windows.Networking.Connectivity.h>

// A connection to a network
struct NetworkConnection
{
    // wifi, ethernet, mobile, other or none
    QString kind = u"none"_s;
    QString name;
    QString ssid;
    // 5G, LTE, 3G, 2G or empty
    QString mobileType;
    // The name and ID of the adapter
    QString adapter;
    QString adapterId;
    QString ipAddress;
    // none, local, constrained or internet
    QString connectivity = u"none"_s;
    bool metered = false;
    // From 0 to 100, or -1 if it is unknown
    int signal = -1;

    bool operator==(const NetworkConnection &) const = default;
    QVariantMap toMap() const;
};

// Returns the connection used for the internet, or the connection of an adapter if its name is given, for example
// Ethernet. Returns nothing if there is none. This blocks and must be called on a thread in a multithreaded COM
// apartment.
std::optional<NetworkConnection> readConnection(const QString &adapter = u"auto"_s);

// Returns the current profile of the adapter with this ID, or null. The profile is a snapshot and isn't updated.
winrt::Windows::Networking::Connectivity::ConnectionProfile connectionProfile(const QString &adapterId);
