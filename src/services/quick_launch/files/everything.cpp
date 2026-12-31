#include "services/quick_launch/files/everything.h"

#include "core/paths.h"
#include "win/windows.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QSettings>

#include <optional>

namespace {

constexpr DWORD FULL_PATH = 0x4;
constexpr DWORD SIZE_OF_FILE = 0x10;
constexpr DWORD BY_NAME = 1;

struct Sdk
{
    void(WINAPI *setSearch)(LPCWSTR);
    void(WINAPI *setMax)(DWORD);
    void(WINAPI *setRequestFlags)(DWORD);
    void(WINAPI *setSort)(DWORD);
    BOOL(WINAPI *query)(BOOL);
    DWORD(WINAPI *getNumResults)();
    DWORD(WINAPI *getMajorVersion)();
    DWORD(WINAPI *getResultFullPathName)(DWORD, LPWSTR, DWORD);
    BOOL(WINAPI *isFolderResult)(DWORD);
    BOOL(WINAPI *getResultSize)(DWORD, LARGE_INTEGER *);
    void(WINAPI *reset)();
};

const Sdk *loadSdk()
{
#ifdef _M_ARM64
    const QString name = u"EverythingARM64.dll"_s;
#else
    const QString name = u"Everything64.dll"_s;
#endif
    const QString path = QDir::toNativeSeparators(paths::librariesDir() + u'/' + name);
    const HMODULE library = LoadLibraryW(win::wide(path));
    if (library == nullptr) {
        qWarning().noquote() << "Could not load" << path << "-" << win::errorText();
        return nullptr;
    }
    static Sdk sdk;
    bool complete = true;
    const auto load = [&]<typename Function>(Function &function, const char *symbol) {
        function = reinterpret_cast<Function>(reinterpret_cast<void *>(GetProcAddress(library, symbol)));
        complete = complete && function != nullptr;
    };
    load(sdk.setSearch, "Everything_SetSearchW");
    load(sdk.setMax, "Everything_SetMax");
    load(sdk.setRequestFlags, "Everything_SetRequestFlags");
    load(sdk.setSort, "Everything_SetSort");
    load(sdk.query, "Everything_QueryW");
    load(sdk.getNumResults, "Everything_GetNumResults");
    load(sdk.getMajorVersion, "Everything_GetMajorVersion");
    load(sdk.getResultFullPathName, "Everything_GetResultFullPathNameW");
    load(sdk.isFolderResult, "Everything_IsFolderResult");
    load(sdk.getResultSize, "Everything_GetResultSize");
    load(sdk.reset, "Everything_Reset");
    if (!complete)
        qWarning().noquote() << path << "isn't the SDK of Everything";
    return complete ? &sdk : nullptr;
}

const Sdk *sdk()
{
    static const Sdk *loaded = loadSdk();
    return loaded;
}

} // namespace

bool everything::isRunning()
{
    return sdk() != nullptr && sdk()->getMajorVersion() != 0;
}

QList<FoundFile> everything::search(const QString &query, int most)
{
    QList<FoundFile> found;
    if (sdk() == nullptr)
        return found;
    sdk()->setSearch(win::wide(query));
    sdk()->setMax(DWORD(most));
    sdk()->setRequestFlags(FULL_PATH | SIZE_OF_FILE);
    sdk()->setSort(BY_NAME);
    if (sdk()->query(TRUE)) {
        std::vector<wchar_t> path(32768);
        for (DWORD i = 0; i < sdk()->getNumResults(); ++i) {
            const DWORD length = sdk()->getResultFullPathName(i, path.data(), DWORD(path.size()));
            LARGE_INTEGER size{};
            const bool isFolder = sdk()->isFolderResult(i);
            if (!isFolder)
                sdk()->getResultSize(i, &size);
            found.append({QString::fromWCharArray(path.data(), length), isFolder, size.QuadPart});
        }
    }
    sdk()->reset();
    return found;
}

QString everything::program()
{
    QStringList folders;
    for (const QString &key : {uR"(HKEY_LOCAL_MACHINE\SOFTWARE\voidtools\Everything)"_s,
                               uR"(HKEY_LOCAL_MACHINE\SOFTWARE\WOW6432Node\voidtools\Everything)"_s})
        folders.append(QSettings(key, QSettings::NativeFormat).value(u"InstallFolder"_s).toString());
    const QString scoop = qEnvironmentVariable("SCOOP", QDir::homePath() + u"/scoop"_s);
    const QString scoopForAll = qEnvironmentVariable("SCOOP_GLOBAL", qEnvironmentVariable("PROGRAMDATA") + u"/scoop"_s);
    folders << scoop + u"/apps/everything/current"_s << scoopForAll + u"/apps/everything/current"_s
            << qEnvironmentVariable("PROGRAMFILES") + u"/Everything"_s
            << qEnvironmentVariable("PROGRAMFILES(X86)") + u"/Everything"_s;
    for (const QString &folder : std::as_const(folders)) {
        for (const QString &name : {u"Everything64.exe"_s, u"Everything32.exe"_s, u"Everything.exe"_s}) {
            if (!folder.isEmpty() && QFileInfo::exists(folder + u'/' + name))
                return folder + u'/' + name;
        }
    }
    return {};
}
