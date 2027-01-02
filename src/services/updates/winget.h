#pragma once

#include "services/updates/update_tools.h"

namespace winget {

// Uses the COM interface of winget, so there is no text output to parse
updates::Found check();
void install(const QStringList &ids);

} // namespace winget
