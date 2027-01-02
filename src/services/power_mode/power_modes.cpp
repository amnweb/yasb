#include "services/power_mode/power_modes.h"

#include "core/background.h"
#include "win/system/power_scheme.h"

#include <powrprof.h>

namespace {

constexpr GUID NO_SUBGROUP{0xfea3413e, 0x7e05, 0x4911, {0x9a, 0x71, 0x70, 0x03, 0x31, 0xf1, 0xc2, 0x94}};
constexpr GUID PERSONALITY{0x245d8541, 0x3943, 0x4422, {0xb0, 0x25, 0x13, 0xa7, 0x84, 0xf6, 0x79, 0xb7}};
constexpr DWORD BALANCED_PERSONALITY = 2;

struct Mode
{
    const char *id;
    const char *name;
    // Undocumented functions
    GUID guid;
};
constexpr Mode MODES[] = {
    {"efficiency",
     "Best power efficiency",
     {0x961cc777, 0x2547, 0x4f9d, {0x81, 0x74, 0x7d, 0x86, 0x18, 0x1b, 0x8a, 0x7a}}},
    {"balanced", "Balanced", {}},
    {"performance", "Best performance", {0xded574b5, 0x45a0, 0x4f42, {0x87, 0x37, 0x46, 0x34, 0x5c, 0x09, 0xc2, 0x38}}},
};

// Not available in Windows 10
using Get = DWORD(WINAPI *)(GUID *);
using Set = DWORD(WINAPI *)(const GUID *);

template<typename Function>
Function function(const char *name)
{
    static const HMODULE library = LoadLibraryExW(L"powrprof.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(library, name)));
}

QString configured(const char *name)
{
    GUID guid;
    if (const DWORD result = function<Get>(name)(&guid); result != ERROR_SUCCESS)
        throw background::Failure{u"Could not read Windows power modes. "_s + win::errorText(result)};
    for (const Mode &mode : MODES) {
        if (mode.guid == guid)
            return QString::fromLatin1(mode.id);
    }
    return {};
}

bool supportedNow()
{
    return function<Get>("PowerGetUserConfiguredACPowerMode") != nullptr
           && function<Set>("PowerSetUserConfiguredACPowerMode") != nullptr
           && win::power::setting(NO_SUBGROUP, PERSONALITY, false) == BALANCED_PERSONALITY;
}

} // namespace

PowerModes::PowerModes(QObject *parent)
    : QObject(parent)
{
    refresh();
}

QVariantList PowerModes::modes() const
{
    QVariantList modes;
    for (const Mode &mode : MODES)
        modes.append(QVariantMap{{u"id"_s, QString::fromLatin1(mode.id)}, {u"name"_s, QString::fromLatin1(mode.name)}});
    return modes;
}

PowerModes::State PowerModes::read()
{
    if (!supportedNow())
        return {};
    return {true, configured("PowerGetUserConfiguredACPowerMode"), configured("PowerGetUserConfiguredDCPowerMode")};
}

void PowerModes::ask(const QString &mode, const QString &source)
{
    m_loading = true;
    m_error.clear();
    emit changed();
    background::run(
        this,
        [mode, source] {
            const auto *wanted = std::find_if(std::begin(MODES), std::end(MODES),
                                              [&](const Mode &other) { return mode == QLatin1StringView(other.id); });
            if (wanted != std::end(MODES) && supportedNow()) {
                const auto set = function<Set>(source == u"ac"_s ? "PowerSetUserConfiguredACPowerMode"
                                                                 : "PowerSetUserConfiguredDCPowerMode");
                if (const DWORD result = set(&wanted->guid); result != ERROR_SUCCESS)
                    throw background::Failure{u"Could not change the power mode. "_s + win::errorText(result)};
            }
            return read();
        },
        [this, mode, source](const State &state, const QString &error) {
            m_loading = false;
            m_error = error;
            if (error.isEmpty()) {
                m_state = state;
                if (!mode.isEmpty() && (source == u"ac"_s ? state.ac : state.dc) != mode)
                    m_error = u"Windows did not apply the requested power mode."_s;
            }
            emit changed();
        },
        mode.isEmpty() ? u"Could not read Windows power modes."_s : u"Could not change the power mode."_s);
}

void PowerModes::refresh()
{
    if (!m_loading)
        ask({}, {});
}

void PowerModes::setMode(const QString &id, const QString &source)
{
    if (m_loading || !m_state.supported)
        return;
    const bool known = std::any_of(std::begin(MODES), std::end(MODES),
                                   [&](const Mode &mode) { return id == QLatin1StringView(mode.id); });
    if (!known || (source != u"ac"_s && source != u"dc"_s)) {
        m_error = u"Invalid power mode or power source."_s;
        emit changed();
        return;
    }
    ask(id, source);
}
