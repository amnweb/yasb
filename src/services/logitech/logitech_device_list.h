#pragma once

#include "services/common/row_list.h"
#include "services/logitech/logitech_devices.h"

// A list of Logitech devices with the roles id, name, kind, connection, online, percent, level, charging, full, voltage
// and source. They are described in LogitechDevice and hidpp::Battery.
class LogitechDeviceList : public RowList<LogitechDevice>
{
public:
    explicit LogitechDeviceList(QObject *parent = nullptr);

    void update(const QList<LogitechDevice> &devices);
};
