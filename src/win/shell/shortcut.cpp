#include "win/shell/shortcut.h"

#include "win/shell/shell.h"
#include "win/text.h"
#include "win/windows.h"

#include <propsys.h>

#include <propkey.h>
#include <shlobj_core.h>
#include <winrt/base.h>

std::optional<win::Shortcut> win::readShortcut(const QString &path)
{
    winrt::com_ptr<IShellLinkW> link;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(link.put()))))
        return std::nullopt;
    const auto file = link.try_as<IPersistFile>();
    if (file == nullptr || FAILED(file->Load(wide(path), STGM_READ)))
        return std::nullopt;
    Shortcut shortcut;
    wchar_t text[INFOTIPSIZE * 4];
    const int size = int(std::size(text));
    const auto read = [&text](HRESULT result) { return SUCCEEDED(result) ? QString::fromWCharArray(text) : QString(); };
    text[0] = 0;
    shortcut.target = read(link->GetPath(text, size, nullptr, 0));
    text[0] = 0;
    shortcut.arguments = read(link->GetArguments(text, size));
    text[0] = 0;
    shortcut.directory = expandEnvironment(read(link->GetWorkingDirectory(text, size)));
    text[0] = 0;
    shortcut.description = read(link->GetDescription(text, size)).trimmed();
    text[0] = 0;
    shortcut.iconFile = expandEnvironment(read(link->GetIconLocation(text, size, &shortcut.iconIndex)));
    if (const auto store = link.try_as<IPropertyStore>()) {
        shortcut.appId = textProperty(store.get(), PKEY_AppUserModel_ID);
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ToastActivatorCLSID, &value)) && value.vt == VT_CLSID)
            shortcut.toastActivator = QUuid(*value.puuid);
        PropVariantClear(&value);
    }
    return shortcut;
}
