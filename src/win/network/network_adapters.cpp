// Must be included before windows.h
#include <winsock2.h>
#include <ws2ipdef.h>

#include "win/network/network_adapters.h"

#include <QUuid>

#include <iphlpapi.h>
#include <ws2tcpip.h>

#include <memory>
#include <stdexcept>

namespace {

QString ipv4Of(const IP_ADAPTER_ADDRESSES &adapter)
{
    for (const auto *address = adapter.FirstUnicastAddress; address != nullptr; address = address->Next) {
        if (address->Address.lpSockaddr->sa_family != AF_INET)
            continue;
        wchar_t text[INET_ADDRSTRLEN]{};
        InetNtopW(AF_INET, &reinterpret_cast<const sockaddr_in *>(address->Address.lpSockaddr)->sin_addr, text,
                  std::size(text));
        return QString::fromWCharArray(text);
    }
    return {};
}

// Finds the first adapter that matches. The loopback adapter is ignored.
template<typename Wanted>
std::optional<win::NetworkAdapter> findAdapter(Wanted wanted)
{
    constexpr ULONG FLAGS = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    // The initial size recommended by Microsoft, so that a second call is rarely needed. The adapters can also change
    // between two calls.
    ULONG size = 15 * 1024, result = ERROR_BUFFER_OVERFLOW;
    std::unique_ptr<std::byte[]> buffer;
    for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
        buffer = std::make_unique<std::byte[]>(size);
        result = GetAdaptersAddresses(AF_UNSPEC, FLAGS, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.get()),
                                      &size);
    }
    if (result == ERROR_NO_DATA)
        return std::nullopt;
    if (result != ERROR_SUCCESS)
        throw std::runtime_error(win::errorText(result).toLocal8Bit().toStdString());
    for (const auto *each = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.get()); each != nullptr;
         each = each->Next) {
        if (each->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
            continue;
        win::NetworkAdapter adapter{.name = QString::fromWCharArray(each->FriendlyName), .index = each->IfIndex};
        // AdapterName contains the ID in uppercase with braces
        adapter.id = QUuid::fromString(QLatin1StringView(each->AdapterName)).toString(QUuid::WithoutBraces);
        if (adapter.name.isEmpty() || !wanted(adapter) || !win::readCounters(adapter))
            continue;
        adapter.ipAddress = ipv4Of(*each);
        return adapter;
    }
    return std::nullopt;
}

} // namespace

std::optional<win::NetworkAdapter> win::networkAdapter(const QString &id)
{
    return findAdapter([&](const NetworkAdapter &adapter) { return adapter.id == id; });
}

QString win::networkAdapterId(const QString &name)
{
    const auto adapter = findAdapter(
        [&](const NetworkAdapter &adapter) { return adapter.name.compare(name, Qt::CaseInsensitive) == 0; });
    return adapter ? adapter->id : QString();
}

bool win::readCounters(NetworkAdapter &adapter)
{
    MIB_IF_ROW2 row{};
    row.InterfaceIndex = adapter.index;
    if (GetIfEntry2(&row) != ERROR_SUCCESS)
        return false;
    adapter.uploaded = row.OutOctets;
    adapter.downloaded = row.InOctets;
    adapter.connected = row.OperStatus == IfOperStatusUp;
    return true;
}

QString win::adapterDescription(ULONG index)
{
    MIB_IF_ROW2 row{};
    row.InterfaceIndex = index;
    return GetIfEntry2(&row) == ERROR_SUCCESS ? QString::fromWCharArray(row.Description) : QString();
}
