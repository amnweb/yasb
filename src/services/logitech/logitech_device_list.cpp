#include "services/logitech/logitech_device_list.h"

namespace {

template<typename Value>
auto battery(Value hidpp::Battery::*value)
{
    return [value](const LogitechDevice &device) { return QVariant(device.battery.*value); };
}

} // namespace

LogitechDeviceList::LogitechDeviceList(QObject *parent)
    : RowList({{"id", &LogitechDevice::id},
               {"name", &LogitechDevice::name},
               {"kind", &LogitechDevice::kind},
               {"connection", &LogitechDevice::connection},
               {"online", &LogitechDevice::online},
               {"percent", battery(&hidpp::Battery::percent)},
               {"level", battery(&hidpp::Battery::level)},
               {"charging", battery(&hidpp::Battery::charging)},
               {"full", battery(&hidpp::Battery::full)},
               {"voltage", battery(&hidpp::Battery::voltage)},
               {"source", battery(&hidpp::Battery::source)}},
              parent)
{
}

void LogitechDeviceList::update(const QList<LogitechDevice> &devices)
{
    if (replaceRows(devices))
        emit countChanged();
}
