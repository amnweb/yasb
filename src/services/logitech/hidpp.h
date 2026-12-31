#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

// HID++, the protocol of Logitech receivers and devices. A report contains its type, the index of the device, a feature
// or register, and the data.
namespace hidpp {

// The types of reports and their lengths
constexpr quint8 SHORT_REPORT = 0x10;
constexpr quint8 LONG_REPORT = 0x11;
constexpr int SHORT_LENGTH = 7;
constexpr int LONG_LENGTH = 20;

// The index of the receiver itself, or of a device that is connected directly
constexpr quint8 RECEIVER = 0xFF;
// The range of indices for paired devices
constexpr int FIRST_PAIRED = 1;
constexpr int LAST_PAIRED = 6;

// Commands and registers of a receiver
constexpr quint8 SET_REGISTER = 0x80;
constexpr quint8 GET_REGISTER = 0x81;
constexpr quint8 REGISTER_NOTIFICATIONS = 0x00;
constexpr quint8 REGISTER_CONNECTIONS = 0x02;
// A flag in the first register: send a notification when a device connects or disconnects
constexpr quint32 NOTIFY_WIRELESS = 0x000100;
// A value for the second register: request a notification for every paired device
constexpr quint8 ANNOUNCE_DEVICES = 0x02;

// Features of a device. Their index is different for each device and is requested with the root feature.
constexpr quint8 ROOT_INDEX = 0;
constexpr quint16 DEVICE_INFO = 0x0003;
constexpr quint16 DEVICE_NAME = 0x0005;
constexpr quint16 BATTERY_STATUS = 0x1000;
constexpr quint16 BATTERY_VOLTAGE = 0x1001;
constexpr quint16 UNIFIED_BATTERY = 0x1004;

struct Battery
{
    // -1 if the device only reports a level or can't measure at the moment
    int percent = -1;
    // critical, low, good, full or empty
    QString level;
    bool charging = false;
    // Fully charged and still connected to power
    bool full = false;
    // In mV, or -1 if it is unknown
    int voltage = -1;
    // How the value was measured: percent, steps, voltage, level or empty
    QString source;

    bool operator==(const Battery &) const = default;
};

quint8 byteAt(const QByteArray &bytes, qsizetype index);

// A request to a device. The response contains the same id. It is between 1 and 15, because 0 is used for
// notifications.
struct Request
{
    quint8 index;
    quint8 feature;
    quint8 function;
    quint8 id;

    QByteArray report(const QByteArray &parameters) const;
    bool isAnsweredBy(const QByteArray &report) const;
    bool isRefusedBy(const QByteArray &report) const;
};

// A request for a register of the receiver
struct RegisterRequest
{
    // SET_REGISTER or GET_REGISTER
    quint8 action;
    quint8 address;

    QByteArray report(const QByteArray &parameters) const;
    bool isAnsweredBy(const QByteArray &report) const;
    bool isRefusedBy(const QByteArray &report) const;
};

// A notification of the receiver that a device has connected or disconnected
struct ConnectionChange
{
    int index;
    bool connected;
    bool operator==(const ConnectionChange &) const = default;
};
std::optional<ConnectionChange> connectionChange(const QByteArray &report);

// A notification of a device
struct Event
{
    int index;
    quint8 feature;
    int number;
    bool operator==(const Event &) const = default;
};
std::optional<Event> event(const QByteArray &report);

// Converts the type from DEVICE_NAME to a name such as mouse or keyboard
QString kindOf(int type);

// The function number that returns the battery status
quint8 batteryFunction(quint16 feature);
// The function that returns the capabilities, if the feature has one, and whether the response means that the device
// measures exact percentages
std::optional<quint8> capabilityFunction(quint16 feature);
bool measuresPercent(quint16 feature, const QByteArray &capability);
std::optional<Battery> battery(quint16 feature, const QByteArray &answer, bool exact = true);

QString levelOfSteps(int value);
// Estimates the level of a lithium battery
int percentOfVoltage(int millivolts);

} // namespace hidpp
