#pragma once

#include "win/windows.h"

#include <QList>
#include <QString>

namespace win {

// A TCP connection, or a port on which a program is listening
struct Port
{
    bool isTcp = true;
    // Includes the port, for example 127.0.0.1:80 or [::1]:80
    QString local;
    quint16 localPort = 0;
    // Empty for UDP
    QString remote;
    quint16 remotePort = 0;
    // The name used by netstat, for example LISTENING. Empty for UDP.
    QString state;
    DWORD process = 0;
};

// IPv4 comes before IPv6, and TCP before UDP
QList<Port> openPorts();

} // namespace win
