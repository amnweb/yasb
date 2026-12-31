#include "win/system/power_scheme.h"

#include "core/background.h"

#include <powrprof.h>

GUID win::power::activeScheme()
{
    GUID *active = nullptr;
    const DWORD result = PowerGetActiveScheme(nullptr, &active);
    if (result != ERROR_SUCCESS || active == nullptr)
        throw background::Failure{u"Windows did not return an active power plan. "_s + errorText(result)};
    const GUID scheme = *active;
    LocalFree(active);
    return scheme;
}

std::optional<DWORD> win::power::setting(const GUID &group, const GUID &setting, bool onBattery)
{
    const GUID scheme = activeScheme();
    DWORD value = 0;
    const auto read = onBattery ? PowerReadDCValueIndex : PowerReadACValueIndex;
    if (read(nullptr, &scheme, &group, &setting, &value) != ERROR_SUCCESS)
        return std::nullopt;
    return value;
}
