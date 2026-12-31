#include "services/windows/app_id.h"

#include "win/system/process.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <ole2.h>

#include <comdef.h>
#include <exdisp.h>
#include <shldisp.h>
#include <shobjidl.h>
#include <winrt/base.h>

namespace {

template<typename Read>
QString textOf(Read read)
{
    _bstr_t text;
    return SUCCEEDED(read(text.GetAddress())) ? QString::fromWCharArray(text, text.length()) : QString();
}

// The shell name of the current folder, for example ::{CLSID}
QString shellNameOf(IWebBrowser2 *browser)
{
    winrt::com_ptr<IDispatch> document, item;
    winrt::com_ptr<Folder> folder;
    winrt::com_ptr<FolderItem> self;
    if (FAILED(browser->get_Document(document.put())) || document == nullptr)
        return {};
    const auto view = document.try_as<IShellFolderViewDual>();
    if (view == nullptr || FAILED(view->get_Folder(folder.put())) || folder == nullptr)
        return {};
    const auto folder2 = folder.try_as<Folder2>();
    if (folder2 == nullptr || FAILED(folder2->get_Self(self.put())) || self == nullptr)
        return {};
    return textOf([&](BSTR *text) { return self->get_Path(text); });
}

// The folder of a File Explorer window. If it has several tabs, the first one is used.
QString folderOf(HWND window)
{
    winrt::com_ptr<IShellWindows> windows;
    long count = 0;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(windows.put())))
        || FAILED(windows->get_Count(&count)))
        return {};
    for (long index = 0; index < count; ++index) {
        VARIANT number{};
        number.vt = VT_I4;
        number.lVal = index;
        winrt::com_ptr<IDispatch> item;
        // Null if the window was closed in the meantime
        if (windows->Item(number, item.put()) != S_OK || item == nullptr)
            continue;
        const auto browser = item.try_as<IWebBrowser2>();
        SHANDLE_PTR handle = 0;
        if (browser == nullptr || FAILED(browser->get_HWND(&handle)) || reinterpret_cast<HWND>(handle) != window)
            continue;
        const QString location = textOf([&](BSTR *text) { return browser->get_LocationURL(text); });
        if (location.startsWith(u"file:///"_s))
            return QDir::toNativeSeparators(QUrl::fromPercentEncoding(location.sliced(8).toUtf8()));
        if (!location.isEmpty())
            return location;
        // Only special folders have no URL
        if (const QString name = shellNameOf(browser.get()); name.contains(u"::{"_s))
            return name;
    }
    return {};
}

bool isPrelaunched(const OpenWindow &window)
{
    if (!window.canBePrelaunched())
        return false;
    winrt::com_ptr<IVirtualDesktopManager> desktops;
    GUID desktop{};
    // A prelaunched window is not assigned to any virtual desktop
    return FAILED(CoCreateInstance(CLSID_VirtualDesktopManager, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(desktops.put())))
           || FAILED(desktops->GetWindowDesktopId(window.handle, &desktop)) || desktop == GUID{};
}

bool isExplorer(const OpenWindow &window)
{
    return window.process().compare(u"explorer.exe"_s, Qt::CaseInsensitive) == 0;
}

// These programs run many different tools that can only be identified by their arguments
QString toolArguments(const OpenWindow &window)
{
    const QString process = window.process().toLower();
    if (process != u"mmc.exe"_s && process != u"rundll32.exe"_s)
        return {};
    const QString line = win::processCommandLine(window.processId).trimmed();
    const qsizetype end = line.startsWith(u'"') ? line.indexOf(u'"', 1) : line.indexOf(u' ');
    return end < 0 ? QString() : line.sliced(end + 1).trimmed();
}

} // namespace

AppId AppId::parse(const QString &id)
{
    static const QHash<QString, Kind> kinds{{u"aumid"_s, App}, {u"explorer"_s, Folder}, {u"path"_s, Program}};
    const qsizetype colon = id.indexOf(u':');
    AppId parsed{colon < 0 ? Unknown : kinds.value(id.first(colon), Unknown), id.sliced(colon + 1), {}};
    if (const qsizetype bar = parsed.value.indexOf(u'|'); bar >= 0) {
        parsed.arguments = parsed.value.sliced(bar + 1);
        parsed.value.truncate(bar);
    }
    return parsed;
}

bool AppId::isRecycleBin() const
{
    return value.contains(RECYCLE_BIN_CLSID, Qt::CaseInsensitive)
           || value.contains(u"RecycleBinFolder"_s, Qt::CaseInsensitive);
}

QString appIdOf(const OpenWindow &window)
{
    if (isPrelaunched(window))
        return {};
    if (const QString id = win::windowAppId(window.handle); !id.isEmpty())
        return AppId::ofApp(id);
    if (isExplorer(window)) {
        if (const QString folder = folderOf(window.handle); !folder.isEmpty())
            return AppId::ofFolder(folder);
    }
    if (window.program.isEmpty())
        return AppId::ofWindow(window.handle);
    const QStringList paths = programPaths(window.program);
    const QString id = u"path:"_s + (paths.size() > 1 ? paths.last() : window.program);
    const QString arguments = toolArguments(window);
    return arguments.isEmpty() ? id : id + u'|' + arguments;
}

QString appName(const OpenWindow &window)
{
    if (isExplorer(window))
        return window.title;
    QString name;
    if (const AppId id = AppId::parse(window.appId); id.kind == AppId::App)
        name = win::packagedAppName(id.value);
    if (name.isEmpty()) {
        // The frame belongs to ApplicationFrameHost.exe. The process of the app owns the window inside it.
        const HWND content = FindWindowExW(window.handle, nullptr, L"Windows.UI.Core.CoreWindow", nullptr);
        name = win::processAppName(content != nullptr ? win::windowProcess(content) : window.processId);
    }
    return !name.isEmpty() ? name : !window.title.isEmpty() ? window.title : window.process();
}

QStringList programPaths(const QString &program)
{
    if (program.isEmpty())
        return {};
    const QFileInfo file(program);
    // Resolves links, for example the "current" folder of Scoop apps
    const QString real = file.canonicalFilePath();
    QStringList paths{QDir::toNativeSeparators(real.isEmpty() ? file.absoluteFilePath() : real).toLower()};
    const QDir folder = file.absoluteDir();
    static const QRegularExpression version(uR"(^\d[\d.]*$)"_s);
    if (folder.dirName().startsWith(u"app-"_s, Qt::CaseInsensitive)
        || (version.match(folder.dirName()).hasMatch()
            && folder.path().contains(u"/scoop/apps/"_s, Qt::CaseInsensitive)))
        paths.append(QDir::toNativeSeparators(QFileInfo(folder.path()).path() + u'/' + file.fileName()).toLower());
    return paths;
}
