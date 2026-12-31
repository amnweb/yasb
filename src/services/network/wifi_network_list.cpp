#include "services/network/wifi_network_list.h"

#include <tuple>

using win::WifiNetwork;

WifiNetworkList::WifiNetworkList(QObject *parent)
    : RowList({{"ssid", &WifiNetwork::ssid},
               {"hidden", [](const WifiNetwork &network) { return network.ssid.isEmpty(); }},
               {"quality", &WifiNetwork::quality},
               {"secured", &WifiNetwork::secured},
               {"connected", &WifiNetwork::connected},
               {"known", [](const WifiNetwork &network) { return !network.profile.isEmpty(); }},
               {"autoConnect", &WifiNetwork::autoConnect}},
              parent)
{
}

void WifiNetworkList::update(QList<WifiNetwork> networks)
{
    std::ranges::stable_sort(networks, {}, [](const WifiNetwork &network) {
        return std::tuple(!network.connected, network.ssid.isEmpty(), -network.quality);
    });
    if (replaceRows(networks))
        emit countChanged();
}
