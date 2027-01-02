#pragma once

#include "services/logitech/hidpp.h"

#include <QList>
#include <QSet>

#include <deque>
#include <functional>
#include <map>

// A wireless Logitech device
struct LogitechDevice
{
    QString id;
    QString name;
    // For example mouse or keyboard. Empty if it is unknown.
    QString kind;
    // receiver, bluetooth or usb
    QString connection;
    bool online = true;
    hidpp::Battery battery;

    bool operator==(const LogitechDevice &) const = default;
};

// The communication between LogitechDevices and the hardware. Notifications that arrive in the meantime are passed to
// LogitechDevices::onReport().
class HidppLink
{
public:
    virtual ~HidppLink() = default;

    // Returns the response. Empty if the device returned an error, is asleep or was disconnected.
    virtual std::optional<QByteArray> ask(const QString &endpoint, quint8 index, quint8 feature, quint8 function,
                                          const QByteArray &parameters = {}) = 0;
    // A request for a register of the receiver
    virtual std::optional<QByteArray> askRegister(const QString &endpoint, quint8 action, quint8 address,
                                                  const QByteArray &parameters = {}) = 0;
};

// All devices with a battery. An endpoint is a receiver with its devices, or a device that is connected directly. This
// class must only be used by one thread.
class LogitechDevices
{
public:
    // Called with the devices. Online devices come first, then they are sorted by name.
    using Changed = std::function<void(const QList<LogitechDevice> &devices)>;

    LogitechDevices(HidppLink &link, Changed changed)
        : m_link(link)
        , m_changed(std::move(changed))
    {
    }

    void open(const QString &endpoint, bool bluetooth);
    // The endpoint was disconnected. Its devices are kept with their last battery level.
    void close(const QString &endpoint);
    void onReport(const QString &endpoint, const QByteArray &report);
    // Reads the battery level of all online devices
    void refresh();

    // Requests take time, so they are queued
    bool hasTasks() const { return !m_tasks.empty(); }
    bool readsBatteries() const;
    void doTask();

private:
    // The endpoint and the index of the device
    using Key = std::pair<QString, int>;
    struct Device
    {
        LogitechDevice shown;
        quint16 batteryFeature = 0;
        quint8 batteryIndex = 0;
        // Whether the device measures percentages and not only a few steps
        bool exact = true;
        // A unique ID that doesn't depend on the connection. Can be empty.
        QByteArray unit;

        bool isSame(const Device &other) const;
    };
    struct Task
    {
        // Probe reads all details of a device, Battery only its level
        enum What { Probe, Battery } what;
        Key key;
        bool operator==(const Task &) const = default;
    };

    void addTask(Task::What what, const Key &key);
    void probe(const Key &key);
    void readBattery(const Key &key);
    std::optional<QByteArray> ask(const Key &key, quint8 feature, quint8 function, const QByteArray &parameters = {});
    // Returns the index of a feature, 0 if the device doesn't support it, or nothing if it doesn't respond
    std::optional<quint8> indexOf(const Key &key, quint16 feature);
    void readName(const Key &key, LogitechDevice &device);
    QByteArray readUnit(const Key &key);

    void setBattery(Device &device, const hidpp::Battery &battery);
    void setOffline(const std::function<bool(const Key &)> &which);
    void tell() const;

    HidppLink &m_link;
    const Changed m_changed;
    // The connection type of every endpoint
    std::map<QString, QString> m_endpoints;
    std::map<Key, Device> m_devices;
    QSet<Key> m_withoutBattery;
    std::deque<Task> m_tasks;
};
