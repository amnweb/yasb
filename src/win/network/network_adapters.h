#pragma once

#include "win/windows.h"

#include <QString>

#include <optional>

namespace win {

// A network adapter and its counters
struct NetworkAdapter
{
    // In lowercase without braces
    QString id;
    // The name shown in Windows, for example Ethernet or Wi-Fi
    QString name;
    // The IPv4 address
    QString ipAddress;
    ULONG index = 0;
    // In bytes since the adapter was started
    quint64 uploaded = 0;
    quint64 downloaded = 0;
    bool connected = false;
};

std::optional<NetworkAdapter> networkAdapter(const QString &id);
// Finds the ID of an adapter by its name, ignoring case
QString networkAdapterId(const QString &name);
// Returns false if the adapter no longer exists
bool readCounters(NetworkAdapter &adapter);
// The model, for example Intel(R) Ethernet Controller I225-V
QString adapterDescription(ULONG index);

} // namespace win
