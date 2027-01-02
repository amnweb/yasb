#pragma once

#include "win/windows.h"

#include <functional>
#include <optional>

// Windows Notification Facility (WNF): states that are shared by parts of Windows. There is no documented API.
namespace win::wnf {

inline constexpr quint64 QUIET_HOURS_PROFILE = 0x0D83063EA3BF1C75;
// The number of notifications in the notification center. Available since Windows 11.
inline constexpr quint64 NOTIFICATION_TOTAL = 0x0D83063EA3B8D035;
// The number of new notifications. Used on Windows 10.
inline constexpr quint64 NOTIFICATIONS_UNREAD = 0x0D83063EA3BC1035;
// 0 is off, 1 is on and 2 is automatic
inline constexpr quint64 ENERGY_SAVER_OVERRIDE = 0x41C6013DA3BC3075;
inline constexpr quint64 ENERGY_SAVER_STATE = 0x41C6013DA3BC2075;
// Available since Windows 11 24H2
inline constexpr quint64 ENERGY_SAVER_STATE_V2 = 0x41C6013DA3BDC875;

// Returns the first 32 bits of the state. Empty if this version of Windows doesn't have it.
std::optional<quint32> read(quint64 state);
// Returns whether Windows has accepted the value. Logs a warning if not.
bool publish(quint64 state, quint32 value);
// Calls changed on a thread of Windows, once immediately and then after every change until YASB exits
void subscribe(quint64 state, std::function<void()> changed);

} // namespace win::wnf
