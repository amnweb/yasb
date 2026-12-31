#include "services/logitech/logitech_devices.h"

#include <algorithm>
#include <tuple>

using hidpp::byteAt;

namespace {

QByteArray bigEndian(quint32 value, int size)
{
    QByteArray bytes;
    for (int shift = (size - 1) * 8; shift >= 0; shift -= 8)
        bytes.append(char(value >> shift & 0xFF));
    return bytes;
}

} // namespace

bool LogitechDevices::Device::isSame(const Device &other) const
{
    return unit.isEmpty() || other.unit.isEmpty() ? shown.name == other.shown.name : unit == other.unit;
}

void LogitechDevices::open(const QString &endpoint, bool bluetooth)
{
    m_endpoints[endpoint] = bluetooth ? u"bluetooth"_s : u"receiver"_s;
    const Key self(endpoint, hidpp::RECEIVER);
    if (bluetooth) {
        addTask(Task::Probe, self);
        return;
    }
    // Receivers don't support features, so this must be a device
    if (indexOf(self, hidpp::DEVICE_NAME)) {
        m_endpoints[endpoint] = u"usb"_s;
        addTask(Task::Probe, self);
        return;
    }
    if (const auto answer = m_link.askRegister(endpoint, hidpp::GET_REGISTER, hidpp::REGISTER_NOTIFICATIONS)) {
        const quint32 flags = byteAt(*answer, 0) << 16 | byteAt(*answer, 1) << 8 | byteAt(*answer, 2);
        if ((flags & hidpp::NOTIFY_WIRELESS) == 0)
            m_link.askRegister(endpoint, hidpp::SET_REGISTER, hidpp::REGISTER_NOTIFICATIONS,
                               bigEndian(flags | hidpp::NOTIFY_WIRELESS, 3));
    }
    if (!m_link.askRegister(endpoint, hidpp::SET_REGISTER, hidpp::REGISTER_CONNECTIONS,
                            bigEndian(hidpp::ANNOUNCE_DEVICES, 1))) {
        for (int index = hidpp::FIRST_PAIRED; index <= hidpp::LAST_PAIRED; ++index)
            addTask(Task::Probe, {endpoint, index});
    }
}

void LogitechDevices::close(const QString &endpoint)
{
    m_endpoints.erase(endpoint);
    std::erase_if(m_tasks, [&](const Task &task) { return task.key.first == endpoint; });
    setOffline([&](const Key &key) { return key.first == endpoint; });
}

void LogitechDevices::onReport(const QString &endpoint, const QByteArray &report)
{
    if (const auto change = hidpp::connectionChange(report)) {
        const Key changed(endpoint, change->index);
        if (change->connected)
            addTask(Task::Probe, changed);
        else
            setOffline([&](const Key &key) { return key == changed; });
        return;
    }
    const auto event = hidpp::event(report);
    const auto connection = m_endpoints.find(endpoint);
    if (!event || connection == m_endpoints.end())
        return;
    // A notification of the receiver itself, for example about pairing
    if (connection->second == u"receiver" && event->index == hidpp::RECEIVER)
        return;
    const Key key(endpoint, event->index);
    const auto device = m_devices.find(key);
    if (device == m_devices.end()) {
        // An unknown device has woken up, so request its details
        if (!m_withoutBattery.contains(key))
            addTask(Task::Probe, key);
    } else if (event->feature == device->second.batteryIndex && event->number == 0) {
        if (const auto battery = hidpp::battery(device->second.batteryFeature, report.sliced(4), device->second.exact))
            setBattery(device->second, *battery);
    }
}

void LogitechDevices::refresh()
{
    for (const auto &[key, device] : m_devices) {
        if (device.shown.online)
            addTask(Task::Battery, key);
    }
}

bool LogitechDevices::readsBatteries() const
{
    return std::ranges::find(m_tasks, Task::Battery, &Task::what) != m_tasks.end();
}

void LogitechDevices::addTask(Task::What what, const Key &key)
{
    const auto has = [this](const Task &task) { return std::ranges::find(m_tasks, task) != m_tasks.end(); };
    // A probe also reads the battery
    if (!has({what, key}) && !has({Task::Probe, key}))
        m_tasks.push_back({what, key});
}

void LogitechDevices::doTask()
{
    if (m_tasks.empty())
        return;
    const Task task = m_tasks.front();
    m_tasks.pop_front();
    if (!m_endpoints.contains(task.key.first))
        return;
    if (task.what == Task::Probe)
        probe(task.key);
    else
        readBattery(task.key);
}

std::optional<QByteArray> LogitechDevices::ask(const Key &key, quint8 feature, quint8 function,
                                               const QByteArray &parameters)
{
    return m_link.ask(key.first, quint8(key.second), feature, function, parameters);
}

std::optional<quint8> LogitechDevices::indexOf(const Key &key, quint16 feature)
{
    const auto answer = ask(key, hidpp::ROOT_INDEX, 0, bigEndian(feature, 2));
    return answer ? std::optional(byteAt(*answer, 0)) : std::nullopt;
}

void LogitechDevices::readBattery(const Key &key)
{
    const auto known = m_devices.find(key);
    if (known == m_devices.end())
        return;
    const quint16 feature = known->second.batteryFeature;
    const auto answer = ask(key, known->second.batteryIndex, hidpp::batteryFunction(feature));
    // Other reports may have changed the list while we were waiting, so look up the device again
    const auto device = m_devices.find(key);
    if (!answer || device == m_devices.end())
        return;
    if (const auto battery = hidpp::battery(feature, *answer, device->second.exact))
        setBattery(device->second, *battery);
}

void LogitechDevices::probe(const Key &key)
{
    Device device;
    for (const quint16 feature : {hidpp::UNIFIED_BATTERY, hidpp::BATTERY_STATUS, hidpp::BATTERY_VOLTAGE}) {
        const auto index = indexOf(key, feature);
        // No response: there is no device paired with this index, or it is asleep
        if (!index)
            return;
        if (*index != 0) {
            device.batteryFeature = feature;
            device.batteryIndex = *index;
            break;
        }
    }
    if (device.batteryIndex == 0) {
        m_withoutBattery.insert(key);
        return;
    }
    if (const auto function = hidpp::capabilityFunction(device.batteryFeature)) {
        const auto capability = ask(key, device.batteryIndex, *function);
        device.exact = !capability || hidpp::measuresPercent(device.batteryFeature, *capability);
    }
    const auto answer = ask(key, device.batteryIndex, hidpp::batteryFunction(device.batteryFeature));
    const auto battery = answer ? hidpp::battery(device.batteryFeature, *answer, device.exact)
                                : std::optional<hidpp::Battery>();
    device.unit = readUnit(key);
    readName(key, device.shown);
    // The receiver may have been unplugged in the meantime
    const auto connection = m_endpoints.find(key.first);
    if (connection == m_endpoints.end())
        return;
    device.shown.id = u"%1#%2"_s.arg(key.first).arg(key.second);
    device.shown.connection = connection->second;
    if (battery)
        device.shown.battery = *battery;
    else if (const auto known = m_devices.find(key); known != m_devices.end())
        device.shown.battery = known->second.shown.battery;

    // Remove the old entry of this device if it was connected in a different way before
    std::erase_if(m_devices, [&](const auto &other) {
        return other.first != key && !other.second.shown.online && other.second.isSame(device);
    });
    m_devices[key] = device;
    tell();
}

QByteArray LogitechDevices::readUnit(const Key &key)
{
    const auto index = indexOf(key, hidpp::DEVICE_INFO);
    if (index.value_or(0) == 0)
        return {};
    const QByteArray unit = ask(key, *index, 0).value_or(QByteArray()).mid(1, 4);
    return unit.count('\0') == unit.size() ? QByteArray() : unit;
}

void LogitechDevices::readName(const Key &key, LogitechDevice &device)
{
    device.name = u"Logitech device"_s;
    const auto index = indexOf(key, hidpp::DEVICE_NAME);
    if (index.value_or(0) == 0)
        return;
    const int length = byteAt(ask(key, *index, 0).value_or(QByteArray()), 0);
    QByteArray name;
    while (name.size() < length) {
        // The name doesn't fit in one report, so read it in parts
        const auto part = ask(key, *index, 1, bigEndian(quint32(name.size()), 1));
        if (!part || part->isEmpty())
            break;
        name += part->first(std::min(part->size(), length - name.size()));
    }
    if (const QString text = QString::fromUtf8(name).remove(u'\0').trimmed(); !text.isEmpty())
        device.name = text;
    if (const auto type = ask(key, *index, 2); type && !type->isEmpty())
        device.kind = hidpp::kindOf(byteAt(*type, 0));
}

void LogitechDevices::setBattery(Device &device, const hidpp::Battery &battery)
{
    if (device.shown.online && device.shown.battery == battery)
        return;
    device.shown.online = true;
    device.shown.battery = battery;
    tell();
}

void LogitechDevices::setOffline(const std::function<bool(const Key &)> &which)
{
    bool changed = false;
    for (auto device = m_devices.begin(); device != m_devices.end();) {
        const auto next = std::next(device);
        if (which(device->first) && device->second.shown.online) {
            changed = true;
            // For example because it is now connected with Bluetooth
            const bool elsewhere = std::ranges::any_of(m_devices, [&](const auto &other) {
                return other.first != device->first && other.second.shown.online && other.second.isSame(device->second);
            });
            if (elsewhere)
                m_devices.erase(device);
            else
                device->second.shown.online = false;
        }
        device = next;
    }
    if (changed)
        tell();
}

void LogitechDevices::tell() const
{
    QList<LogitechDevice> devices;
    for (const auto &[key, device] : m_devices)
        devices.append(device.shown);
    std::ranges::stable_sort(
        devices, {}, [](const LogitechDevice &device) { return std::tuple(!device.online, device.name.toLower()); });
    m_changed(devices);
}
