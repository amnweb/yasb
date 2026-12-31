#pragma once

#include <QString>
#include <QVariantList>

// Reads the battery usage recorded by Windows for about the last week, which is also shown in the Windows settings.
// These functions wait for a Windows service and throw background::Failure if there is no data.
namespace battery {

// All recorded levels from oldest to newest: [{stamp, percent, pluggedIn, state: active, standby or off}]
QVariantList readLevels(int hours);
// The share of every app of the energy used on battery, or of all energy, in descending order: [{name, percent, icon}]
QVariantList readApps(int hours, bool includePluggedIn);

// A record of the battery level. Times are in units of 100 ns since 1601.
struct ChargeRecord
{
    quint64 time;
    // The upper byte contains the new state and the lower one the previous state
    quint64 state;
    quint64 capacity;
    quint64 fullCapacity;
};
QVariantList toLevels(QList<ChargeRecord> records);

} // namespace battery
