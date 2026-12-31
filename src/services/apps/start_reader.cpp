#include "core/background.h"
#include "services/apps/start_apps.h"
#include "win/text.h"

#include <QDir>
#include <QDirListing>
#include <QFileInfo>
#include <QSettings>

#include <shlobj_core.h>
#include <shlwapi.h>

#include <propkey.h>
#include <winrt/base.h>

namespace {

QString displayName(IShellItem2 *item, SIGDN form)
{
    wchar_t *text = nullptr;
    return SUCCEEDED(item->GetDisplayName(form, &text)) ? win::takeText(text) : QString();
}

QString property(IShellItem2 *item, const PROPERTYKEY &key)
{
    wchar_t *text = nullptr;
    return SUCCEEDED(item->GetString(key, &text)) ? win::takeText(text) : QString();
}

QList<StartApp> readApps()
{
    winrt::com_ptr<IShellItem> folder;
    winrt::check_hresult(SHCreateItemFromParsingName(L"shell:::{4234d49b-0245-4df3-b780-3893943456e1}", nullptr,
                                                     IID_PPV_ARGS(folder.put())));
    winrt::com_ptr<IEnumShellItems> items;
    winrt::check_hresult(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(items.put())));
    QList<StartApp> apps;
    for (winrt::com_ptr<IShellItem> next; items->Next(1, next.put(), nullptr) == S_OK; next = nullptr) {
        const auto item = next.try_as<IShellItem2>();
        if (item == nullptr)
            continue;
        StartApp app{.id = displayName(item.get(), SIGDN_PARENTRELATIVEPARSING),
                     .name = displayName(item.get(), SIGDN_NORMALDISPLAY)};
        if (!app.isPackaged()) {
            app.target = property(item.get(), PKEY_Link_TargetParsingPath);
            app.arguments = property(item.get(), PKEY_Link_Arguments);
        }
        apps.append(app);
    }
    std::ranges::stable_sort(apps, {}, [](const StartApp &app) { return app.name.toCaseFolded(); });
    return apps;
}

QList<StartShortcut> readShortcuts()
{
    QList<StartShortcut> shortcuts;
    for (const char *variable : {"APPDATA", "PROGRAMDATA"}) {
        const QString menu = qEnvironmentVariable(variable) + u"/Microsoft/Windows/Start Menu"_s;
        // Don't use the flags for files only, because Qt treats shortcuts as links and would skip them
        for (const auto &file : QDirListing(menu, {u"*.lnk"_s, u"*.url"_s}, QDirListing::IteratorFlag::Recursive))
            shortcuts.append({file.completeBaseName(), QDir::toNativeSeparators(file.absoluteFilePath())});
    }
    return shortcuts;
}

// If the text refers to a resource in a file, for example @shell32.dll,-1, returns the text of the resource
QString resolved(const QString &text)
{
    if (!text.startsWith(u'@'))
        return text;
    wchar_t resource[1024];
    return SUCCEEDED(SHLoadIndirectString(win::wide(text), resource, UINT(std::size(resource)), nullptr))
               ? QString::fromWCharArray(resource)
               : QString();
}

QList<ControlPanelItem> readControlPanel()
{
    const QSettings names(
        uR"(HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\ControlPanel\NameSpace)"_s,
        QSettings::NativeFormat);
    QList<ControlPanelItem> items;
    for (const QString &clsid : names.childGroups()) {
        const QSettings key(uR"(HKEY_CLASSES_ROOT\CLSID\)"_s + clsid, QSettings::NativeFormat);
        const auto value = [&key](QAnyStringView name) { return resolved(key.value(name).toString()); };
        ControlPanelItem item{.name = value("LocalizedString"),
                              .clsid = clsid,
                              .canonicalName = key.value("System.ApplicationName").toString(),
                              .description = value("InfoTip")};
        if (item.name.isEmpty())
            item.name = value("Default");
        if (!item.canonicalName.isEmpty() && !item.name.isEmpty())
            items.append(item);
    }
    return items;
}

template<typename Read>
auto orEmpty(Read read, const QString &what) -> decltype(read())
{
    try {
        return read();
    } catch (...) {
        background::caught(u"Could not read %1"_s.arg(what));
        return {};
    }
}

} // namespace

StartContent readStart()
{
    return {orEmpty(readApps, u"all apps"_s), orEmpty(readShortcuts, u"the shortcuts in the Start menu"_s),
            orEmpty(readControlPanel, u"the items of the Control Panel"_s)};
}
