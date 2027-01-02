#pragma once

#include "win/windows.h"

#include <optional>

// Reads and changes the settings of the active power plan
namespace win::power {

// Returns the active plan. Throws background::Failure if it can't be read.
GUID activeScheme();
// Reads a setting of the active plan for battery or plugged in
std::optional<DWORD> setting(const GUID &group, const GUID &setting, bool onBattery);

} // namespace win::power
