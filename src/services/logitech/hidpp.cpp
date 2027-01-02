#include "services/logitech/hidpp.h"

#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr quint8 CONNECTION = 0x41;
// These values replace the feature index if a receiver or device returns an error
constexpr quint8 RECEIVER_ERROR = 0x8F;
constexpr quint8 DEVICE_ERROR = 0xFF;

struct Charge
{
    int millivolts;
    int percent;
};
// Values from Solaar
constexpr std::array<Charge, 13> CHARGES{{{3500, 0},
                                          {3579, 2},
                                          {3646, 5},
                                          {3671, 10},
                                          {3717, 20},
                                          {3751, 30},
                                          {3778, 40},
                                          {3811, 50},
                                          {3859, 60},
                                          {3922, 70},
                                          {3989, 80},
                                          {4067, 90},
                                          {4186, 100}}};

QByteArray bytes(std::initializer_list<quint8> values, const QByteArray &more, int length)
{
    QByteArray report;
    for (const quint8 value : values)
        report.append(char(value));
    return (report + more).leftJustified(length, '\0');
}

QString levelOfPercent(int percent)
{
    return percent >= 90 ? u"full"_s : percent >= 50 ? u"good"_s : percent >= 20 ? u"low"_s : u"critical"_s;
}

hidpp::Battery unifiedBattery(int percent, int levels, int status, bool exact)
{
    hidpp::Battery battery{.charging = status == 1 || status == 2, .full = status == 3, .source = u"level"_s};
    battery.level = (levels & 8) != 0   ? u"full"_s
                    : (levels & 4) != 0 ? u"good"_s
                    : (levels & 2) != 0 ? u"low"_s
                    : (levels & 1) != 0 ? u"critical"_s
                                        : QString();
    if (exact && percent > 0) {
        battery.percent = std::min(percent, 100);
        battery.source = u"percent"_s;
    }
    return battery;
}

hidpp::Battery batteryStatus(int value, int status, bool exact)
{
    hidpp::Battery battery{.charging = status == 1 || status == 2 || status == 4,
                           .full = status == 3,
                           .source = exact ? u"percent"_s : u"steps"_s};
    if (battery.full) {
        battery.percent = 100;
        battery.level = u"full"_s;
    } else if (value > 0) {
        // The percentage is 0 if the device can't measure it, for example while charging
        battery.percent = std::min(value, 100);
        battery.level = exact ? levelOfPercent(value) : hidpp::levelOfSteps(value);
    }
    return battery;
}

hidpp::Battery batteryVoltage(int millivolts, int flags)
{
    // The lowest bits: 0 means charging, 1 full and 2 an error
    const bool onPower = (flags & 0x80) != 0;
    const bool critical = (flags & 0x20) != 0;
    const int percent = hidpp::percentOfVoltage(millivolts);
    return {.percent = percent,
            .level = critical ? u"critical"_s : levelOfPercent(percent),
            .charging = onPower && (flags & 0x07) == 0,
            .full = onPower && (flags & 0x07) == 1,
            .voltage = millivolts,
            .source = u"voltage"_s};
}

} // namespace

quint8 hidpp::byteAt(const QByteArray &bytes, qsizetype index)
{
    return index < bytes.size() ? quint8(bytes[index]) : quint8(0);
}

QByteArray hidpp::Request::report(const QByteArray &parameters) const
{
    return bytes({LONG_REPORT, index, feature, quint8(function << 4 | id)}, parameters, LONG_LENGTH);
}

bool hidpp::Request::isAnsweredBy(const QByteArray &report) const
{
    return report.startsWith(bytes({LONG_REPORT, index, feature, quint8(function << 4 | id)}, {}, 4));
}

bool hidpp::Request::isRefusedBy(const QByteArray &report) const
{
    if (report.size() < 5 || byteAt(report, 1) != index)
        return false;
    const bool refusal = byteAt(report, 2) == DEVICE_ERROR
                         || (byteAt(report, 0) == SHORT_REPORT && byteAt(report, 2) == RECEIVER_ERROR);
    return refusal && byteAt(report, 3) == feature && byteAt(report, 4) == quint8(function << 4 | id);
}

QByteArray hidpp::RegisterRequest::report(const QByteArray &parameters) const
{
    return bytes({SHORT_REPORT, RECEIVER, action, address}, parameters, SHORT_LENGTH);
}

bool hidpp::RegisterRequest::isAnsweredBy(const QByteArray &report) const
{
    return report.size() >= 4 && byteAt(report, 1) == RECEIVER && byteAt(report, 2) == action
           && byteAt(report, 3) == address;
}

bool hidpp::RegisterRequest::isRefusedBy(const QByteArray &report) const
{
    return report.size() >= 5 && byteAt(report, 1) == RECEIVER && byteAt(report, 2) == RECEIVER_ERROR
           && byteAt(report, 3) == action && byteAt(report, 4) == address;
}

std::optional<hidpp::ConnectionChange> hidpp::connectionChange(const QByteArray &report)
{
    // Unifying receivers send a short report and Bolt receivers a long one
    const quint8 kind = byteAt(report, 0);
    const int index = byteAt(report, 1);
    if (report.size() < SHORT_LENGTH || (kind != SHORT_REPORT && kind != LONG_REPORT) || byteAt(report, 2) != CONNECTION
        || index < FIRST_PAIRED || index > LAST_PAIRED)
        return std::nullopt;
    return ConnectionChange{index, (byteAt(report, 4) & 0x40) == 0};
}

std::optional<hidpp::Event> hidpp::event(const QByteArray &report)
{
    const quint8 feature = byteAt(report, 2);
    if (report.size() < 4 || byteAt(report, 0) != LONG_REPORT || feature == ROOT_INDEX || feature == DEVICE_ERROR
        || (byteAt(report, 3) & 0x0F) != 0)
        return std::nullopt;
    return Event{byteAt(report, 1), feature, byteAt(report, 3) >> 4};
}

QString hidpp::kindOf(int type)
{
    static const QStringList kinds{u"keyboard"_s, u"remote"_s,    u"numpad"_s,         u"mouse"_s,
                                   u"touchpad"_s, u"trackball"_s, u"presenter"_s,      u"receiver"_s,
                                   u"headset"_s,  u"webcam"_s,    u"steering wheel"_s, u"joystick"_s,
                                   u"gamepad"_s,  u"dock"_s,      u"speaker"_s,        u"microphone"_s};
    return kinds.value(type);
}

quint8 hidpp::batteryFunction(quint16 feature)
{
    return feature == UNIFIED_BATTERY ? 1 : 0;
}

std::optional<quint8> hidpp::capabilityFunction(quint16 feature)
{
    if (feature == UNIFIED_BATTERY)
        return quint8(0);
    if (feature == BATTERY_STATUS)
        return quint8(1);
    return std::nullopt;
}

bool hidpp::measuresPercent(quint16 feature, const QByteArray &capability)
{
    if (capability.size() < 2)
        return true;
    const bool measures = (byteAt(capability, 1) & 0x02) != 0;
    // The older feature also returns the number of levels
    return measures && (feature == UNIFIED_BATTERY || byteAt(capability, 0) >= 10);
}

std::optional<hidpp::Battery> hidpp::battery(quint16 feature, const QByteArray &answer, bool exact)
{
    if (answer.size() < 3)
        return std::nullopt;
    const int first = byteAt(answer, 0), second = byteAt(answer, 1), third = byteAt(answer, 2);
    switch (feature) {
    case UNIFIED_BATTERY:
        return unifiedBattery(first, second, third, exact);
    case BATTERY_STATUS:
        return batteryStatus(first, third, exact);
    case BATTERY_VOLTAGE:
        return batteryVoltage(first << 8 | second, third);
    default:
        return std::nullopt;
    }
}

QString hidpp::levelOfSteps(int value)
{
    return value <= 10 ? u"critical"_s : value < 30 ? u"low"_s : value <= 80 ? u"good"_s : u"full"_s;
}

int hidpp::percentOfVoltage(int millivolts)
{
    const auto above = std::ranges::lower_bound(CHARGES, millivolts, {}, &Charge::millivolts);
    if (above == CHARGES.begin())
        return 0;
    if (above == CHARGES.end())
        return 100;
    const Charge &below = *(above - 1);
    const double part = double(millivolts - below.millivolts) / (above->millivolts - below.millivolts);
    return int(std::lround(below.percent + (above->percent - below.percent) * part));
}
