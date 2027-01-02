// Must be included before windows.h
#include <winsock2.h>
#include <ws2ipdef.h>

#include "win/network/ports.h"

#include <QHostAddress>

#include <iphlpapi.h>

#include <memory>

namespace {

// The order is the one of MIB_TCP_STATE
QString stateName(DWORD state)
{
    static const QStringList names{QString(),         u"CLOSED"_s,      u"LISTENING"_s,  u"SYN_SENT"_s,
                                   u"SYN_RECEIVED"_s, u"ESTABLISHED"_s, u"FIN_WAIT_1"_s, u"FIN_WAIT_2"_s,
                                   u"CLOSE_WAIT"_s,   u"CLOSING"_s,     u"LAST_ACK"_s,   u"TIME_WAIT"_s,
                                   u"DELETE_TCB"_s};
    return names.value(state);
}

// Windows returns addresses and ports in network byte order
quint16 portOf(DWORD port)
{
    return ntohs(u_short(port));
}

QString endpoint(DWORD address, DWORD port)
{
    return u"%1:%2"_s.arg(QHostAddress(ntohl(address)).toString()).arg(portOf(port));
}

QString endpoint(const UCHAR (&address)[16], DWORD port)
{
    return u"[%1]:%2"_s.arg(QHostAddress(address).toString()).arg(portOf(port));
}

// Reads the rows of a table. The table can grow after its size was requested, so this is repeated if necessary.
template<typename Table, typename Read, typename Add>
void readTable(Read read, Add add)
{
    ULONG size = 0;
    std::unique_ptr<std::byte[]> buffer;
    DWORD result = read(nullptr, &size);
    while (result == ERROR_INSUFFICIENT_BUFFER) {
        size += 4096;
        buffer = std::make_unique<std::byte[]>(size);
        result = read(buffer.get(), &size);
    }
    if (result != NO_ERROR) {
        qWarning().noquote() << "Could not read the open ports -" << win::errorText(result);
        return;
    }
    if (buffer == nullptr)
        return;
    const auto &table = *reinterpret_cast<const Table *>(buffer.get());
    for (DWORD i = 0; i < table.dwNumEntries; ++i)
        add(table.table[i]);
}

} // namespace

QList<win::Port> win::openPorts()
{
    QList<Port> ports;
    const auto readTcp = [](ULONG family) {
        return [family](void *buffer, ULONG *size) {
            return GetExtendedTcpTable(buffer, size, TRUE, family, TCP_TABLE_OWNER_PID_ALL, 0);
        };
    };
    const auto readUdp = [](ULONG family) {
        return [family](void *buffer, ULONG *size) {
            return GetExtendedUdpTable(buffer, size, TRUE, family, UDP_TABLE_OWNER_PID, 0);
        };
    };
    readTable<MIB_TCPTABLE_OWNER_PID>(readTcp(AF_INET), [&](const MIB_TCPROW_OWNER_PID &row) {
        ports.append({true, endpoint(row.dwLocalAddr, row.dwLocalPort), portOf(row.dwLocalPort),
                      endpoint(row.dwRemoteAddr, row.dwRemotePort), portOf(row.dwRemotePort), stateName(row.dwState),
                      row.dwOwningPid});
    });
    readTable<MIB_TCP6TABLE_OWNER_PID>(readTcp(AF_INET6), [&](const MIB_TCP6ROW_OWNER_PID &row) {
        ports.append({true, endpoint(row.ucLocalAddr, row.dwLocalPort), portOf(row.dwLocalPort),
                      endpoint(row.ucRemoteAddr, row.dwRemotePort), portOf(row.dwRemotePort), stateName(row.dwState),
                      row.dwOwningPid});
    });
    readTable<MIB_UDPTABLE_OWNER_PID>(readUdp(AF_INET), [&](const MIB_UDPROW_OWNER_PID &row) {
        ports.append(
            {false, endpoint(row.dwLocalAddr, row.dwLocalPort), portOf(row.dwLocalPort), {}, 0, {}, row.dwOwningPid});
    });
    readTable<MIB_UDP6TABLE_OWNER_PID>(readUdp(AF_INET6), [&](const MIB_UDP6ROW_OWNER_PID &row) {
        ports.append(
            {false, endpoint(row.ucLocalAddr, row.dwLocalPort), portOf(row.dwLocalPort), {}, 0, {}, row.dwOwningPid});
    });
    return ports;
}
