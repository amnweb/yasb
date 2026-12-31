#pragma once

#include <QString>

#include <optional>

// The data that Windows and the driver report about the battery
struct BatteryStatus
{
    // In percent
    int charge = 0;
    bool charging = false;
    bool pluggedIn = false;
    // In seconds. Only set if Windows has an estimate.
    std::optional<int> timeRemaining;
    // In watts. Negative while discharging.
    std::optional<double> rate;
    std::optional<double> voltage;
    // In mWh
    std::optional<quint32> capacity;
    std::optional<quint32> fullCapacity;
    std::optional<quint32> designedCapacity;
    // In °C
    std::optional<double> temperature;
    std::optional<quint32> cycleCount;
    QString chemistry;
};

// Returns nothing if the PC has no battery
std::optional<BatteryStatus> readBattery();
