#include "services/network/network_connection.h"

#include "win/network/network_adapters.h"
#include "win/text.h"

#include <QUuid>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>

using namespace winrt::Windows::Networking::Connectivity;

namespace {

// Interface types defined by IANA
constexpr quint32 ETHERNET = 6;
constexpr quint32 MOBILE_BROADBAND[] = {243, 244};

NetworkAdapter adapterOf(const ConnectionProfile &profile)
{
    try {
        return profile.NetworkAdapter();
    } catch (const winrt::hresult_invalid_argument &) {
        // Some connections have no adapter, for example a VPN
        return nullptr;
    }
}

QString idOf(const NetworkAdapter &adapter)
{
    return QUuid(GUID(adapter.NetworkAdapterId())).toString(QUuid::WithoutBraces);
}

// The network type that Windows shows after the name of the operator
QString mobileTypeOf(const ConnectionProfile &profile)
{
    // While a mobile connection is being restored, Windows returns a profile without details
    if (!profile.IsWwanConnectionProfile())
        return {};
    const auto current = profile.WwanConnectionProfileDetails().GetCurrentDataClass();
    const auto has = [current](WwanDataClass classes) { return (current & classes) != WwanDataClass::None; };
    if (has(WwanDataClass::NewRadioNonStandalone | WwanDataClass::NewRadioStandalone))
        return u"5G"_s;
    if (has(WwanDataClass::LteAdvanced))
        return u"LTE"_s;
    if (has(WwanDataClass::Umts | WwanDataClass::Hsdpa | WwanDataClass::Hsupa))
        return u"3G"_s;
    return has(WwanDataClass::Gprs | WwanDataClass::Edge) ? u"2G"_s : QString();
}

QString connectivityOf(const ConnectionProfile &profile)
{
    switch (profile.GetNetworkConnectivityLevel()) {
    case NetworkConnectivityLevel::LocalAccess:
        return u"local"_s;
    case NetworkConnectivityLevel::ConstrainedInternetAccess:
        return u"constrained"_s;
    case NetworkConnectivityLevel::InternetAccess:
        return u"internet"_s;
    default:
        return u"none"_s;
    }
}

} // namespace

QVariantMap NetworkConnection::toMap() const
{
    return {
        {u"kind"_s, kind},           {u"name"_s, name},
        {u"ssid"_s, ssid},           {u"mobileType"_s, mobileType},
        {u"adapter"_s, adapter},     {u"adapterId"_s, adapterId},
        {u"ipAddress"_s, ipAddress}, {u"connectivity"_s, connectivity},
        {u"metered"_s, metered},     {u"signal"_s, signal},
    };
}

ConnectionProfile connectionProfile(const QString &adapterId)
{
    const auto isOnAdapter = [&](const ConnectionProfile &profile) {
        const NetworkAdapter adapter = profile != nullptr ? adapterOf(profile) : nullptr;
        return adapter != nullptr && idOf(adapter) == adapterId;
    };
    // Add this one first, because the list of connections may not contain a VPN
    if (const auto internet = NetworkInformation::GetInternetConnectionProfile(); isOnAdapter(internet))
        return internet;
    ConnectionProfileFilter connected;
    connected.IsConnected(true);
    for (const ConnectionProfile &profile : NetworkInformation::FindConnectionProfilesAsync(connected).get()) {
        if (isOnAdapter(profile))
            return profile;
    }
    return nullptr;
}

std::optional<NetworkConnection> readConnection(const QString &name)
{
    ConnectionProfile profile = nullptr;
    if (name == u"auto"_s)
        profile = NetworkInformation::GetInternetConnectionProfile();
    else if (const QString id = win::networkAdapterId(name); !id.isEmpty())
        profile = connectionProfile(id);
    const NetworkAdapter networkAdapter = profile != nullptr ? adapterOf(profile) : nullptr;
    if (networkAdapter == nullptr)
        return std::nullopt;

    NetworkConnection connection{.adapterId = idOf(networkAdapter), .connectivity = connectivityOf(profile)};
    if (profile.IsWlanConnectionProfile()) {
        connection.kind = u"wifi"_s;
        connection.ssid = win::text(profile.WlanConnectionProfileDetails().GetConnectedSsid());
    } else if (networkAdapter.IanaInterfaceType() == ETHERNET) {
        connection.kind = u"ethernet"_s;
    } else if (std::ranges::find(MOBILE_BROADBAND, networkAdapter.IanaInterfaceType()) != std::end(MOBILE_BROADBAND)) {
        connection.kind = u"mobile"_s;
        connection.mobileType = mobileTypeOf(profile);
    } else {
        connection.kind = u"other"_s;
    }
    // Wi-Fi has up to 4 bars, which don't need location access. Mobile connections have up to 5.
    int fullBars = 4;
    if (connection.kind == u"mobile"_s) {
        fullBars = 5;
        // The name of the profile itself is only an ID
        if (const auto names = profile.GetNetworkNames(); names.Size() > 0)
            connection.name = win::text(names.GetAt(0));
    } else {
        connection.name = win::text(profile.ProfileName());
    }
    if (const auto bars = profile.GetSignalBars())
        connection.signal = std::min(int(bars.Value()), fullBars) * 100 / fullBars;
    const auto cost = profile.GetConnectionCost().NetworkCostType();
    connection.metered = cost == NetworkCostType::Fixed || cost == NetworkCostType::Variable;
    if (const auto adapter = win::networkAdapter(connection.adapterId)) {
        connection.adapter = adapter->name;
        connection.ipAddress = adapter->ipAddress;
    }
    return connection;
}
