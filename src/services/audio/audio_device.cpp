#include "services/audio/audio_device.h"

#include "services/audio/device_names.h"
#include "win/system/process.h"
#include "win/text.h"
#include "win/windows.h"

#include <QDebug>
#include <QHash>
#include <QUuid>

#include <mmdeviceapi.h>

#include <audiopolicy.h>
#include <endpointvolume.h>
#include <winrt/base.h>

#include <cmath>

namespace {

// Undocumented interface that the Windows settings use to change the default device
struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) IPolicyConfig : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(LPCWSTR device, ERole role) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility() = 0;
};
constexpr GUID POLICY_CONFIG_CLIENT{0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};

// System processes that are hidden from the list of apps
const QStringList HIDDEN_PROGRAMS{u"taskhostw.exe"_s, u"audiodg.exe"_s, u"svchost.exe"_s, u"shellhost.exe"_s,
                                  u"shellexperiencehost.exe"_s};

// The display name of the audio session, if the app set one
QString displayName(IAudioSessionControl2 *control)
{
    LPWSTR text = nullptr;
    if (FAILED(control->GetDisplayName(&text)))
        return {};
    const QString name = win::takeText(text).trimmed();
    // These are references to a resource and not names
    return name.startsWith(u'@') || name.startsWith(u"ms-resource:"_s) ? QString() : name;
}

float scalar(int volume)
{
    return float(volume) / 100;
}

int percent(float scalar)
{
    return int(std::lround(scalar * 100));
}

// Windows calls these on its own threads, and they must not block
class Callbacks : public winrt::implements<Callbacks, IMMNotificationClient, IAudioEndpointVolumeCallback>
{
public:
    Callbacks(EDataFlow flow, const AudioEvents &events)
        : m_flow(flow)
        , m_events(events)
    {
    }

    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override
    {
        if (flow == m_flow && role == eConsole)
            m_events.deviceChanged();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override
    {
        m_events.deviceChanged();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

    HRESULT STDMETHODCALLTYPE OnNotify(AUDIO_VOLUME_NOTIFICATION_DATA *) override
    {
        m_events.levelChanged();
        return S_OK;
    }

private:
    const EDataFlow m_flow;
    const AudioEvents m_events;
};

class WindowsAudioDevice : public AudioDevice
{
public:
    WindowsAudioDevice(EDataFlow flow, const AudioEvents &events)
        : m_flow(flow)
    {
        const auto callbacks = winrt::make_self<Callbacks>(flow, events);
        m_onDevice = callbacks.as<IMMNotificationClient>();
        m_onLevel = callbacks.as<IAudioEndpointVolumeCallback>();
    }

    ~WindowsAudioDevice() override
    {
        close();
        if (m_enumerator != nullptr)
            m_enumerator->UnregisterEndpointNotificationCallback(m_onDevice.get());
    }

    AudioAnswer answer(const AudioRequest &request) override
    {
        AudioAnswer answer;
        change(request.change);
        bool readsApps = request.readApps;
        for (const auto &[key, appChange] : request.appChanges.asKeyValueRange()) {
            // If this fails, the app has most likely closed, so the list has to be read again
            if (!changeApp(key, appChange))
                readsApps = true;
        }
        if (!request.newDefault.isEmpty())
            makeDefault(request.newDefault);
        if (request.open) {
            close();
            open();
            answer.device = AudioDeviceInfo{m_volume != nullptr, m_name, devices()};
            // The apps now play on the new device
            readsApps |= !m_apps.isEmpty();
        }
        if (readsApps)
            answer.apps = readApps();
        answer.level = level();
        return answer;
    }

private:
    // An app can have several audio sessions. Sessions with the same process and group are shown as one app.
    using Group = std::pair<DWORD, QUuid>;
    struct Playing
    {
        int key;
        winrt::com_ptr<ISimpleAudioVolume> volume;
    };

    void open()
    {
        if (m_enumerator == nullptr && !connect())
            return;
        if (FAILED(m_enumerator->GetDefaultAudioEndpoint(m_flow, eMultimedia, m_device.put())))
            return;
        m_name = audio::deviceName(m_device.get());
        // The volume callbacks only arrive while this interface is held
        const HRESULT result = m_device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                                  m_volume.put_void());
        if (FAILED(result)) {
            qWarning().noquote() << "Could not reach the volume of" << m_name << "-" << win::errorText(DWORD(result));
            return;
        }
        m_volume->RegisterControlChangeNotify(m_onLevel.get());
    }

    bool connect()
    {
        const HRESULT result = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                                IID_PPV_ARGS(m_enumerator.put()));
        if (FAILED(result)) {
            qCritical().noquote() << "Could not reach Windows' audio devices:" << win::errorText(DWORD(result));
            return false;
        }
        m_enumerator->RegisterEndpointNotificationCallback(m_onDevice.get());
        return true;
    }

    void close()
    {
        if (m_volume != nullptr)
            m_volume->UnregisterControlChangeNotify(m_onLevel.get());
        m_volume = nullptr;
        m_device = nullptr;
        m_name.clear();
    }

    std::optional<AudioLevel> level() const
    {
        if (m_volume == nullptr)
            return AudioLevel();
        float volume = 0;
        BOOL muted = FALSE;
        if (FAILED(m_volume->GetMasterVolumeLevelScalar(&volume)) || FAILED(m_volume->GetMute(&muted)))
            return std::nullopt;
        return AudioLevel{percent(volume), bool(muted)};
    }

    void change(const AudioChange &change) const
    {
        if (m_volume == nullptr)
            return;
        HRESULT result = S_OK;
        if (change.volume && FAILED(result = m_volume->SetMasterVolumeLevelScalar(scalar(*change.volume), nullptr)))
            qCritical().noquote() << "Could not set the volume of" << m_name << "-" << win::errorText(DWORD(result));
        if (change.muted && FAILED(result = m_volume->SetMute(*change.muted, nullptr)))
            qCritical().noquote() << "Could not mute" << m_name << "-" << win::errorText(DWORD(result));
    }

    // Returns false if the volume could not be changed
    bool changeApp(int key, const AudioChange &change) const
    {
        const auto app = std::ranges::find(m_apps, key, &Playing::key);
        if (app == m_apps.end())
            return false;
        HRESULT result = S_OK;
        if (change.volume)
            result = app->volume->SetMasterVolume(scalar(*change.volume), nullptr);
        if (SUCCEEDED(result) && change.muted)
            result = app->volume->SetMute(*change.muted, nullptr);
        if (FAILED(result))
            qCritical().noquote() << "Could not change the volume of an app:" << win::errorText(DWORD(result));
        return SUCCEEDED(result);
    }

    static void makeDefault(const QString &id)
    {
        winrt::com_ptr<IPolicyConfig> policy;
        HRESULT result = CoCreateInstance(POLICY_CONFIG_CLIENT, nullptr, CLSCTX_ALL, IID_PPV_ARGS(policy.put()));
        if (SUCCEEDED(result))
            result = policy->SetDefaultEndpoint(win::wide(id), eConsole);
        if (FAILED(result))
            qCritical().noquote() << "Could not change the default audio device:" << win::errorText(DWORD(result));
    }

    QVariantList devices() const
    {
        if (m_enumerator == nullptr)
            return {};
        winrt::com_ptr<IMMDevice> current;
        m_enumerator->GetDefaultAudioEndpoint(m_flow, eConsole, current.put());
        const QString currentId = audio::deviceId(current.get());
        QVariantList devices;
        winrt::com_ptr<IMMDeviceCollection> collection;
        UINT count = 0;
        if (SUCCEEDED(m_enumerator->EnumAudioEndpoints(m_flow, DEVICE_STATE_ACTIVE, collection.put())))
            collection->GetCount(&count);
        for (UINT index = 0; index < count; ++index) {
            winrt::com_ptr<IMMDevice> device;
            if (FAILED(collection->Item(index, device.put())))
                continue;
            const QString id = audio::deviceId(device.get());
            devices.append(QVariantMap{
                {u"id"_s, id}, {u"name"_s, audio::deviceName(device.get())}, {u"current"_s, id == currentId}});
        }
        return devices;
    }

    QList<AudioApp> readApps()
    {
        const QHash<Group, Playing> before = std::exchange(m_apps, {});
        winrt::com_ptr<IAudioSessionManager2> manager;
        winrt::com_ptr<IAudioSessionEnumerator> list;
        int count = 0;
        if (m_device == nullptr
            || FAILED(m_device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, manager.put_void()))
            || FAILED(manager->GetSessionEnumerator(list.put())) || FAILED(list->GetCount(&count)))
            return {};
        QList<AudioApp> apps;
        for (int index = 0; index < count; ++index) {
            winrt::com_ptr<IAudioSessionControl> control;
            if (FAILED(list->GetSession(index, control.put())))
                continue;
            const auto control2 = control.try_as<IAudioSessionControl2>();
            const auto volume = control.try_as<ISimpleAudioVolume>();
            DWORD process = 0;
            GUID groupId{};
            if (control2 == nullptr || volume == nullptr || FAILED(control2->GetProcessId(&process)))
                continue;
            control2->GetGroupingParam(&groupId);
            const Group group(process, groupId);
            const QString program = win::processPath(process).section(u'\\', -1);
            if (program.isEmpty() || HIDDEN_PROGRAMS.contains(program, Qt::CaseInsensitive) || m_apps.contains(group))
                continue;
            const auto known = before.find(group);
            const int key = known != before.end() ? known->key : ++m_lastKey;
            m_apps.insert(group, {key, volume});

            QString name = displayName(control2.get());
            if (name.isEmpty())
                name = win::processAppName(process);
            if (name.isEmpty())
                name = nameOfProgram(program);
            float scalar = 0;
            BOOL muted = FALSE;
            volume->GetMasterVolume(&scalar);
            volume->GetMute(&muted);
            apps.append({key, process, program, name, win::processAppId(process), {percent(scalar), bool(muted)}});
        }
        std::ranges::stable_sort(apps, {}, [](const AudioApp &app) { return app.name.toLower(); });
        return apps;
    }

    const EDataFlow m_flow;
    winrt::com_ptr<IMMNotificationClient> m_onDevice;
    winrt::com_ptr<IAudioEndpointVolumeCallback> m_onLevel;
    winrt::com_ptr<IMMDeviceEnumerator> m_enumerator;
    winrt::com_ptr<IMMDevice> m_device;
    winrt::com_ptr<IAudioEndpointVolume> m_volume;
    QString m_name;
    // The apps found by the last readApps()
    QHash<Group, Playing> m_apps;
    int m_lastKey = 0;
};

} // namespace

std::shared_ptr<AudioDevice> AudioDevice::ofWindows(AudioFlow flow, const AudioEvents &events)
{
    return std::make_shared<WindowsAudioDevice>(flow == AudioFlow::Output ? eRender : eCapture, events);
}

QString AudioDevice::nameOfProgram(const QString &program)
{
    QString name = program;
    if (name.endsWith(u".exe"_s, Qt::CaseInsensitive))
        name.chop(4);
    name.replace(u'.', u' ');
    bool inWord = false;
    for (QChar &letter : name) {
        letter = inWord ? letter.toLower() : letter.toUpper();
        inWord = letter.isLetter();
    }
    return name;
}
