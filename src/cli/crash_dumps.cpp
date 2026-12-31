#include "cli/crash_dumps.h"

#include "cli/console.h"
#include "core/paths.h"
#include "win/windows.h"

#include <QDir>

#include <dbghelp.h>

namespace {

constexpr wchar_t LOCAL_DUMPS[] = LR"(SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps)";
constexpr wchar_t YASB_DUMPS[] = LR"(SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\yasb.exe)";
constexpr wchar_t OWNS_PARENT[] = L"YasbCreatedLocalDumps";
constexpr DWORD DUMP_COUNT = 5;
// Use a custom dump, because a minidump leaves out too much. The flags add handles, indirectly referenced memory and
// the layout of the address space.
constexpr DWORD CUSTOM = 0;
constexpr DWORD DUMP_FLAGS = MiniDumpWithDataSegs | MiniDumpWithHandleData | MiniDumpWithUnloadedModules
                             | MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithProcessThreadData
                             | MiniDumpWithFullMemoryInfo | MiniDumpWithThreadInfo;

LSTATUS setNumber(const wchar_t *name, DWORD value)
{
    return RegSetKeyValueW(HKEY_LOCAL_MACHINE, YASB_DUMPS, name, REG_DWORD, &value, sizeof value);
}

} // namespace

bool crashdumps::enable()
{
    // If the LocalDumps key exists, Windows creates dumps for all applications, even if the key is empty. Creating the
    // key for YASB creates LocalDumps as well, so remember whether it already existed. Then disable only removes it if
    // YASB created it.
    HKEY parent = nullptr;
    const bool parentExisted = RegOpenKeyExW(HKEY_LOCAL_MACHINE, LOCAL_DUMPS, 0, KEY_READ, &parent) == ERROR_SUCCESS;
    if (parentExisted)
        RegCloseKey(parent);

    const QString folder = QDir::toNativeSeparators(paths::configDir() + u"/dumps"_s);
    LSTATUS status = RegSetKeyValueW(HKEY_LOCAL_MACHINE, YASB_DUMPS, L"DumpFolder", REG_EXPAND_SZ, win::wide(folder),
                                     DWORD((folder.size() + 1) * sizeof(wchar_t)));
    const std::pair<const wchar_t *, DWORD> numbers[] = {
        {L"DumpType", CUSTOM}, {L"CustomDumpFlags", DUMP_FLAGS}, {L"DumpCount", DUMP_COUNT}};
    for (const auto &[name, value] : numbers) {
        if (status == ERROR_SUCCESS)
            status = setNumber(name, value);
    }
    if (status == ERROR_SUCCESS && !parentExisted)
        status = setNumber(OWNS_PARENT, 1);
    if (status != ERROR_SUCCESS) {
        console::print(u"Failed to enable crash dumps: "_s + win::errorText(DWORD(status)));
        return false;
    }
    if (!QDir().mkpath(folder))
        console::print(u"Warning: could not create the dump directory."_s);
    console::print(
        u"Crash dumps enabled.\nDumps will be saved to %1\nThe last %2 are kept. Attach the newest one when "
        u"reporting a crash.\nA dump is a snapshot of memory, so it can contain data from your config."_s.arg(folder)
            .arg(DUMP_COUNT));
    return true;
}

bool crashdumps::disable()
{
    DWORD createdParent = 0, size = sizeof createdParent;
    RegGetValueW(HKEY_LOCAL_MACHINE, YASB_DUMPS, OWNS_PARENT, RRF_RT_REG_DWORD, nullptr, &createdParent, &size);
    const LSTATUS status = RegDeleteKeyW(HKEY_LOCAL_MACHINE, YASB_DUMPS);
    if (status == ERROR_FILE_NOT_FOUND) {
        console::print(u"Crash dumps are not enabled."_s);
        return true;
    }
    if (status != ERROR_SUCCESS) {
        console::print(u"Failed to disable crash dumps: "_s + win::errorText(DWORD(status)));
        return false;
    }
    // Only delete the key if nothing else has been added to it
    DWORD keys = 0, values = 0;
    HKEY parent = nullptr;
    if (createdParent != 0 && RegOpenKeyExW(HKEY_LOCAL_MACHINE, LOCAL_DUMPS, 0, KEY_READ, &parent) == ERROR_SUCCESS) {
        const LSTATUS counted = RegQueryInfoKeyW(parent, nullptr, nullptr, nullptr, &keys, nullptr, nullptr, &values,
                                                 nullptr, nullptr, nullptr, nullptr);
        RegCloseKey(parent);
        if (counted == ERROR_SUCCESS && keys == 0 && values == 0)
            RegDeleteKeyW(HKEY_LOCAL_MACHINE, LOCAL_DUMPS);
    }
    console::print(u"Crash dumps disabled. Existing dump files were left in place."_s);
    return true;
}
