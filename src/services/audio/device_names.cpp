#include "services/audio/device_names.h"

#include "win/text.h"

#include <functiondiscoverykeys_devpkey.h>

QString audio::deviceId(IMMDevice *device)
{
    wchar_t *id = nullptr;
    return device != nullptr && SUCCEEDED(device->GetId(&id)) ? win::takeText(id) : QString();
}

QString audio::deviceName(IMMDevice *device)
{
    winrt::com_ptr<IPropertyStore> store;
    if (FAILED(device->OpenPropertyStore(STGM_READ, store.put())))
        return {};
    const QString name = win::textProperty(store.get(), PKEY_Device_FriendlyName);
    return name.isEmpty() ? win::textProperty(store.get(), PKEY_Device_DeviceDesc) : name;
}
