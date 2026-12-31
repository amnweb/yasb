#include "win/system/process.h"

#include "win/handle.h"
#include "win/text.h"

#include <QDebug>

#include <appmodel.h>
#include <winternl.h>
#include <propsys.h>

#include <propkey.h>
#include <propvarutil.h>
#include <psapi.h>
#include <sddl.h>
#include <shellapi.h>
#include <shlobj_core.h>
#include <tlhelp32.h>

#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Management.Deployment.h>

#include <memory>

using winrt::Windows::ApplicationModel::Package;

namespace {

win::Handle openProcess(DWORD process)
{
    return win::Handle(process != 0 ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process) : nullptr);
}

QString pathOf(const win::Handle &process)
{
    wchar_t path[MAX_PATH * 4];
    DWORD size = DWORD(std::size(path));
    if (process == nullptr || !QueryFullProcessImageNameW(process.get(), 0, path, &size))
        return {};
    return QString::fromWCharArray(path, size);
}

// The name of the first app of the package in the Start menu, or the name of the package
QString nameOf(const Package &package)
{
    const auto entries = package.GetAppListEntries();
    if (entries.Size() > 0) {
        if (const QString name = win::text(entries.GetAt(0).DisplayInfo().DisplayName()).trimmed(); !name.isEmpty())
            return name;
    }
    return win::text(package.DisplayName()).trimmed();
}

} // namespace

QList<win::RunningProcess> win::runningProcesses()
{
    QList<RunningProcess> processes;
    const Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W entry{.dwSize = sizeof entry};
    for (BOOL more = Process32FirstW(snapshot.get(), &entry); more; more = Process32NextW(snapshot.get(), &entry))
        processes.append({entry.th32ProcessID, entry.th32ParentProcessID, QString::fromWCharArray(entry.szExeFile)});
    return processes;
}

bool win::isProcessRunning(const QString &program)
{
    return std::ranges::any_of(runningProcesses(), [&](const RunningProcess &process) {
        return process.program.compare(program, Qt::CaseInsensitive) == 0;
    });
}

QString win::processPath(DWORD process)
{
    return pathOf(openProcess(process));
}

HWND win::processWindow(DWORD process)
{
    struct Search
    {
        DWORD process;
        HWND found = nullptr;
    } search{process};
    EnumWindows(
        [](HWND window, LPARAM data) -> BOOL {
            auto &search = *reinterpret_cast<Search *>(data);
            if (windowProcess(window) != search.process || !IsWindowVisible(window)
                || GetWindowTextLengthW(window) == 0)
                return TRUE;
            search.found = window;
            return FALSE;
        },
        LPARAM(&search));
    return search.found;
}

DWORD win::windowProcess(HWND window)
{
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process;
}

QString win::processCommandLine(DWORD process)
{
    // ProcessCommandLineInformation, available since Windows 8.1
    constexpr auto COMMAND_LINE = PROCESSINFOCLASS(60);
    const win::Handle handle = openProcess(process);
    ULONG size = 0;
    if (handle == nullptr)
        return {};
    NtQueryInformationProcess(handle.get(), COMMAND_LINE, nullptr, 0, &size);
    if (size < sizeof(UNICODE_STRING))
        return {};
    const auto buffer = std::make_unique<std::byte[]>(size);
    if (NtQueryInformationProcess(handle.get(), COMMAND_LINE, buffer.get(), size, &size) < 0)
        return {};
    const auto *text = reinterpret_cast<const UNICODE_STRING *>(buffer.get());
    return QString::fromWCharArray(text->Buffer, text->Length / sizeof(wchar_t));
}

quint64 win::processMemory(DWORD process)
{
    PROCESS_MEMORY_COUNTERS counters{.cb = sizeof counters};
    const win::Handle handle = openProcess(process);
    const bool known = handle != nullptr && GetProcessMemoryInfo(handle.get(), &counters, sizeof counters);
    return known ? counters.WorkingSetSize : 0;
}

bool win::endProcess(DWORD process)
{
    const win::Handle handle(OpenProcess(PROCESS_TERMINATE, FALSE, process));
    return handle != nullptr && TerminateProcess(handle.get(), 1);
}

QString win::userSid()
{
    HANDLE opened = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &opened))
        return {};
    const Handle token(opened);
    alignas(TOKEN_USER) std::byte buffer[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    DWORD size = 0;
    wchar_t *text = nullptr;
    if (!GetTokenInformation(token.get(), TokenUser, buffer, sizeof buffer, &size)
        || !ConvertSidToStringSidW(reinterpret_cast<const TOKEN_USER *>(buffer)->User.Sid, &text))
        return {};
    const QString sid = QString::fromWCharArray(text);
    LocalFree(text);
    return sid;
}

QString win::processAppId(DWORD process)
{
    const win::Handle handle = openProcess(process);
    wchar_t id[APPLICATION_USER_MODEL_ID_MAX_LENGTH + 1];
    UINT32 size = UINT32(std::size(id));
    if (handle == nullptr || GetApplicationUserModelId(handle.get(), &size, id) != ERROR_SUCCESS)
        return {};
    return QString::fromWCharArray(id);
}

QString win::windowAppId(HWND window)
{
    winrt::com_ptr<IPropertyStore> store;
    QString id;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(store.put()))))
        id = textProperty(store.get(), PKEY_AppUserModel_ID);
    return id.isEmpty() ? processAppId(windowProcess(window)) : id;
}

QString win::processAppName(DWORD process)
{
    const win::Handle handle = openProcess(process);
    if (handle == nullptr)
        return {};
    wchar_t package[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    UINT32 size = UINT32(std::size(package));
    if (GetPackageFullName(handle.get(), &size, package) == ERROR_SUCCESS) {
        try {
            const winrt::Windows::Management::Deployment::PackageManager packages;
            const Package found = packages.FindPackageForUser(L"", package);
            return found != nullptr ? nameOf(found) : QString();
        } catch (const winrt::hresult_error &error) {
            qWarning() << "Could not read the name of the app" << QString::fromWCharArray(package) << "-"
                       << win::text(error.message()).trimmed();
            return {};
        }
    }
    const QString path = pathOf(handle);
    const QString description = fileVersionString(path, u"FileDescription"_s);
    return description.isEmpty() ? fileVersionString(path, u"ProductName"_s) : description;
}

QString win::packagedAppName(const QString &appId)
{
    // Packaged apps have IDs like Family!App
    const qsizetype mark = appId.indexOf(u'!');
    if (mark <= 0)
        return {};
    try {
        const winrt::Windows::Management::Deployment::PackageManager packages;
        for (const Package &package : packages.FindPackagesForUser(L"", wide(appId.first(mark)))) {
            for (const auto &entry : package.GetAppListEntries()) {
                if (win::text(entry.AppUserModelId()).trimmed() != appId)
                    continue;
                if (const QString name = win::text(entry.DisplayInfo().DisplayName()).trimmed(); !name.isEmpty())
                    return name;
            }
            return win::text(package.DisplayName()).trimmed();
        }
    } catch (const winrt::hresult_error &error) {
        qWarning() << "Could not read the name of the app" << appId << "-" << win::text(error.message()).trimmed();
    }
    return {};
}

QString win::fileVersionString(const QString &path, const QString &name)
{
    const DWORD size = path.isEmpty() ? 0 : GetFileVersionInfoSizeW(wide(path), nullptr);
    if (size == 0)
        return {};
    const auto block = std::make_unique<std::byte[]>(size);
    WORD *translation = nullptr;
    wchar_t *text = nullptr;
    UINT length = 0;
    if (!GetFileVersionInfoW(wide(path), 0, size, block.get())
        || !VerQueryValueW(block.get(), LR"(\VarFileInfo\Translation)", reinterpret_cast<void **>(&translation),
                           &length)
        || length < 2 * sizeof(WORD))
        return {};
    const QString value =
        u"\\StringFileInfo\\%1%2\\%3"_s.arg(translation[0], 4, 16, u'0').arg(translation[1], 4, 16, u'0').arg(name);
    if (!VerQueryValueW(block.get(), wide(value), reinterpret_cast<void **>(&text), &length) || length == 0)
        return {};
    return QString::fromWCharArray(text).trimmed();
}

win::PackageApp win::packageApp(const QString &family)
{
    try {
        const winrt::Windows::Management::Deployment::PackageManager packages;
        for (const Package &package : packages.FindPackagesForUser(L"", wide(family))) {
            const auto entries = package.GetAppListEntries();
            if (entries.Size() == 1)
                return {nameOf(package), win::text(entries.GetAt(0).AppUserModelId()).trimmed()};
            const QString name = win::text(package.DisplayName()).trimmed();
            for (const auto &entry : entries) {
                if (win::text(entry.DisplayInfo().DisplayName()).trimmed() == name)
                    return {name, win::text(entry.AppUserModelId()).trimmed()};
            }
            return {name, {}};
        }
    } catch (const winrt::hresult_error &error) {
        qWarning() << "Could not read the app" << family << "-" << win::text(error.message()).trimmed();
    }
    return {};
}

QString win::packageDescription(const QString &family)
{
    try {
        const winrt::Windows::Management::Deployment::PackageManager packages;
        for (const Package &package : packages.FindPackagesForUser(L"", wide(family))) {
            QStringList parts{win::text(package.DisplayName()).trimmed(),
                              win::text(package.PublisherDisplayName()).trimmed()};
            parts.removeAll(QString());
            return parts.join(u" - "_s);
        }
    } catch (const winrt::hresult_error &error) {
        qWarning() << "Could not read the app" << family << "-" << win::text(error.message()).trimmed();
    }
    return {};
}
