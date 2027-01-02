#include "services/bluetooth/bluetooth_audio.h"

#include "services/audio/device_names.h"
#include "win/text.h"

#include <QDeadlineTimer>
#include <QList>
#include <QSet>
#include <QUuid>

#include <mmdeviceapi.h>

#include <devicetopology.h>
#include <functiondiscoverykeys_devpkey.h>
#include <ks.h>
#include <ksmedia.h>
#include <ksproxy.h>
#include <winrt/base.h>

using winrt::com_ptr;
using namespace std::chrono_literals;

namespace {

constexpr auto TIMEOUT = 10s;
constexpr DWORD CHECK_INTERVAL = 250;

com_ptr<IMMDeviceEnumerator> enumerator()
{
    return winrt::create_instance<IMMDeviceEnumerator>(__uuidof(MMDeviceEnumerator), CLSCTX_ALL);
}

QList<com_ptr<IMMDevice>> endpoints(const com_ptr<IMMDeviceEnumerator> &enumerator)
{
    QList<com_ptr<IMMDevice>> endpoints;
    com_ptr<IMMDeviceCollection> found;
    UINT count = 0;
    if (FAILED(enumerator->EnumAudioEndpoints(eAll, DEVICE_STATEMASK_ALL, found.put()))
        || FAILED(found->GetCount(&count)))
        return {};
    for (UINT index = 0; index < count; ++index) {
        com_ptr<IMMDevice> endpoint;
        if (SUCCEEDED(found->Item(index, endpoint.put())))
            endpoints.append(endpoint);
    }
    return endpoints;
}

// The name, for example Headphones (WH-1000XM4), and the container ID, which is the same for all parts of a device
struct Identity
{
    QString name;
    QUuid container;
};

Identity identityOf(const com_ptr<IMMDevice> &endpoint)
{
    Identity identity{.name = audio::deviceName(endpoint.get())};
    com_ptr<IPropertyStore> store;
    if (FAILED(endpoint->OpenPropertyStore(STGM_READ, store.put())))
        return identity;
    PROPVARIANT value;
    PropVariantInit(&value);
    if (SUCCEEDED(store->GetValue(PKEY_Device_ContainerId, &value)) && value.vt == VT_CLSID)
        identity.container = QUuid(*value.puuid);
    PropVariantClear(&value);
    return identity;
}

bool belongsTo(const Identity &endpoint, const QString &device)
{
    const QString name = device.trimmed();
    return !name.isEmpty() && endpoint.name.contains(name, Qt::CaseInsensitive);
}

// The IDs of the Bluetooth audio drivers connected to an endpoint
QStringList bluetoothFilters(const com_ptr<IMMDevice> &endpoint)
{
    QStringList filters;
    com_ptr<IDeviceTopology> topology;
    UINT count = 0;
    if (FAILED(endpoint->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr, topology.put_void()))
        || FAILED(topology->GetConnectorCount(&count)))
        return {};
    for (UINT index = 0; index < count; ++index) {
        com_ptr<IConnector> connector;
        LPWSTR text = nullptr;
        if (FAILED(topology->GetConnector(index, connector.put())) || FAILED(connector->GetDeviceIdConnectedTo(&text))
            || text == nullptr)
            continue;
        const QString id = win::takeText(text);
        if (id.contains(u"bth"_s, Qt::CaseInsensitive))
            filters.append(id);
    }
    return filters;
}

// Finds the drivers of a device: those with its address or name, and all others with the same container ID
QList<com_ptr<IKsControl>> controlsOf(quint64 address, const QString &name)
{
    struct Filter
    {
        QString id;
        QUuid container;
        bool matches;
    };
    const auto devices = enumerator();
    const QString hex = u"%1"_s.arg(address, 12, 16, u'0');
    QList<Filter> filters;
    QSet<QUuid> containers;
    for (const com_ptr<IMMDevice> &endpoint : endpoints(devices)) {
        const Identity identity = identityOf(endpoint);
        for (const QString &id : bluetoothFilters(endpoint)) {
            const bool matches = belongsTo(identity, name)
                                 || QString(id).remove(u'_').contains(hex, Qt::CaseInsensitive);
            filters.append({id, identity.container, matches});
            if (matches && !identity.container.isNull())
                containers.insert(identity.container);
        }
    }

    QList<com_ptr<IKsControl>> controls;
    QSet<QString> used;
    for (const Filter &filter : std::as_const(filters)) {
        if (!(filter.matches || containers.contains(filter.container)) || used.contains(filter.id))
            continue;
        used.insert(filter.id);
        com_ptr<IMMDevice> device;
        com_ptr<IKsControl> control;
        if (SUCCEEDED(devices->GetDevice(win::wide(filter.id), device.put()))
            && SUCCEEDED(device->Activate(__uuidof(IKsControl), CLSCTX_ALL, nullptr, control.put_void())))
            controls.append(control);
    }
    return controls;
}

} // namespace

std::optional<bool> bluetoothaudio::isConnected(const QString &name)
{
    std::optional<bool> connected;
    for (const com_ptr<IMMDevice> &endpoint : endpoints(enumerator())) {
        if (!belongsTo(identityOf(endpoint), name))
            continue;
        DWORD state = 0;
        connected = connected.value_or(false)
                    || (SUCCEEDED(endpoint->GetState(&state)) && state == DEVICE_STATE_ACTIVE);
    }
    return connected;
}

bluetoothaudio::Result bluetoothaudio::setConnected(quint64 address, const QString &name, bool connected, HANDLE stop)
{
    const std::optional<bool> before = isConnected(name);
    if (!before)
        return Result::NoAudio;
    if (connected && *before)
        return Result::Done;
    const QList<com_ptr<IKsControl>> controls = controlsOf(address, name);
    if (controls.isEmpty())
        return Result::NoAudio;

    KSPROPERTY request{};
    request.Set = KSPROPSETID_BtAudio;
    request.Id = connected ? KSPROPERTY_ONESHOT_RECONNECT : KSPROPERTY_ONESHOT_DISCONNECT;
    request.Flags = KSPROPERTY_TYPE_GET;
    bool accepted = false;
    for (const com_ptr<IKsControl> &control : controls) {
        ULONG size = 0;
        accepted |= SUCCEEDED(control->KsProperty(&request, sizeof(request), nullptr, 0, &size));
    }
    if (!accepted)
        return Result::Refused;

    const QDeadlineTimer deadline(TIMEOUT);
    while (isConnected(name) != connected) {
        if (deadline.hasExpired())
            return Result::Timeout;
        if (WaitForSingleObject(stop, CHECK_INTERVAL) == WAIT_OBJECT_0)
            return Result::Stopped;
    }
    return Result::Done;
}
