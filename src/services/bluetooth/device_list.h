#pragma once

#include "services/bluetooth/bluetooth_device.h"
#include "services/common/row_list.h"

// A list of Bluetooth devices with the roles address, name, kind, connected, known, battery, profiles and canConnect.
// Connected devices come first, then the devices are sorted by name.
class DeviceList : public RowList<BluetoothDevice>
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit DeviceList(QObject *parent = nullptr);

    void update(QList<BluetoothDevice> devices);
    bool contains(const QString &address) const;

Q_SIGNALS:
    void countChanged();
};
