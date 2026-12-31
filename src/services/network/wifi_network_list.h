#pragma once

#include "services/common/row_list.h"
#include "win/network/wlan.h"

// A list of Wi-Fi networks with the roles ssid, hidden, quality, secured, connected, known and autoConnect. The
// connected network comes first, then the networks are sorted by signal strength. Hidden networks are at the end.
class WifiNetworkList : public RowList<win::WifiNetwork>
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit WifiNetworkList(QObject *parent = nullptr);

    void update(QList<win::WifiNetwork> networks);

Q_SIGNALS:
    void countChanged();
};
