#include "services/audio_visualizer/loopback_capture.h"

#include "core/background.h"
#include "services/audio/device_names.h"
#include "win/handle.h"

#include <QDebug>

#include <mmdeviceapi.h>

#include <audioclient.h>
#include <ksmedia.h>
#include <winrt/base.h>

#include <atomic>
#include <cmath>
#include <mutex>
#include <optional>

namespace {

const QString DEFAULT_DEVICE = u"auto"_s;
constexpr REFERENCE_TIME BUFFER = 1'000'000; // 100 ms
// Windows provides data in every period of the device, usually 10 ms. If there is none for this long, nothing is
// playing.
constexpr DWORD SHORTEST_SILENCE = 160;
constexpr DWORD SILENT_PERIODS = 4;
constexpr DWORD FIRST_RETRY = 500;
constexpr DWORD LAST_RETRY = 8000;
// About -100 dB, which is not visible
constexpr float INAUDIBLE = 1e-5f;

// Thrown if YASB doesn't support the audio format. This only changes with another device.
struct UnknownFormat
{
    QString text;
};

// The latest samples of both channels
struct Recent
{
    Spectrum::Window left{};
    Spectrum::Window right{};

    static void append(Spectrum::Window &window, const std::vector<float> &samples)
    {
        const size_t count = std::min(samples.size(), window.size());
        std::shift_left(window.begin(), window.end(), std::ptrdiff_t(count));
        std::copy(samples.end() - std::ptrdiff_t(count), samples.end(), window.end() - std::ptrdiff_t(count));
    }
};

// An open output device
class Stream
{
public:
    Stream(const winrt::com_ptr<IMMDevice> &device, HANDLE ready)
    {
        winrt::check_hresult(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, m_client.put_void()));
        WAVEFORMATEX *mix = nullptr;
        winrt::check_hresult(m_client->GetMixFormat(&mix));
        const std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)> format(mix, CoTaskMemFree);
        readFormat(*format);
        winrt::check_hresult(m_client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                                  AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                                                  BUFFER, 0, format.get(), nullptr));
        REFERENCE_TIME period = 0;
        winrt::check_hresult(m_client->GetDevicePeriod(&period, nullptr));
        silence = std::max(SHORTEST_SILENCE, DWORD(period / 10'000) * SILENT_PERIODS);
        winrt::check_hresult(m_client->SetEventHandle(ready));
        winrt::check_hresult(m_client->GetService(IID_PPV_ARGS(m_capture.put())));
        winrt::check_hresult(m_client->Start());
    }
    ~Stream() { m_client->Stop(); }
    Q_DISABLE_COPY_MOVE(Stream)

    // Reads all available data. Returns whether it is audible.
    bool read(Recent &recent)
    {
        bool audible = false;
        UINT32 waiting = 0;
        while (winrt::check_hresult(m_capture->GetNextPacketSize(&waiting)), waiting > 0) {
            BYTE *data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            winrt::check_hresult(m_capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr));
            const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || !decode(data, frames);
            winrt::check_hresult(m_capture->ReleaseBuffer(frames));
            if (silent)
                continue;
            Recent::append(recent.left, m_left);
            Recent::append(recent.right, m_right);
            audible = true;
        }
        return audible;
    }

    QString describe() const
    {
        return u"%1 Hz, %2 channels, %3"_s.arg(rate)
            .arg(m_channels)
            .arg(m_kind == Float   ? u"float"_s
                 : m_kind == Int16 ? u"16 bit"_s
                                   : u"32 bit"_s);
    }

    int rate = 0;
    // How long there has to be silence before playback counts as stopped, in milliseconds
    DWORD silence = SHORTEST_SILENCE;

private:
    enum Kind { Float, Int16, Int32 };

    void readFormat(const WAVEFORMATEX &format)
    {
        rate = int(format.nSamplesPerSec);
        m_channels = std::max<int>(1, format.nChannels);
        const int bytes = format.nBlockAlign / m_channels;
        GUID kind = GUID_NULL;
        if (format.wFormatTag == WAVE_FORMAT_EXTENSIBLE
            && format.cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX))
            kind = reinterpret_cast<const WAVEFORMATEXTENSIBLE &>(format).SubFormat;
        const bool isFloat = format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT || kind == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        const bool isInteger = format.wFormatTag == WAVE_FORMAT_PCM || kind == KSDATAFORMAT_SUBTYPE_PCM;
        if (isFloat && bytes == 4)
            m_kind = Float;
        else if (isInteger && bytes == 2)
            m_kind = Int16;
        else if (isInteger && bytes == 4)
            m_kind = Int32;
        else
            throw UnknownFormat{u"%1 with %2 bytes a sample"_s.arg(format.wFormatTag).arg(bytes)};
    }

    // Copies the first two channels to m_left and m_right. Returns whether they are audible.
    bool decode(const BYTE *data, UINT32 frames)
    {
        switch (m_kind) {
        case Float:
            return decodeAs(reinterpret_cast<const float *>(data), frames, 1.0f);
        case Int16:
            return decodeAs(reinterpret_cast<const qint16 *>(data), frames, 1.0f / 32768);
        case Int32:
            return decodeAs(reinterpret_cast<const qint32 *>(data), frames, 1.0f / 2147483648.0f);
        }
        return false;
    }
    template<typename Sample>
    bool decodeAs(const Sample *samples, UINT32 frames, float scale)
    {
        m_left.resize(frames);
        m_right.resize(frames);
        const int second = m_channels > 1 ? 1 : 0;
        float loudest = 0;
        for (UINT32 frame = 0; frame < frames; ++frame, samples += m_channels) {
            m_left[frame] = float(samples[0]) * scale;
            m_right[frame] = float(samples[second]) * scale;
            loudest = std::max({loudest, std::abs(m_left[frame]), std::abs(m_right[frame])});
        }
        return loudest > INAUDIBLE;
    }

    winrt::com_ptr<IAudioClient> m_client;
    winrt::com_ptr<IAudioCaptureClient> m_capture;
    Kind m_kind = Float;
    int m_channels = 2;
    std::vector<float> m_left;
    std::vector<float> m_right;
};

} // namespace

class LoopbackCapture::Thread : public std::enable_shared_from_this<Thread>
{
public:
    Thread(const QString &device, const Receiver &receiver)
        : m_source(device)
        , m_receiver(receiver)
    {
    }

    void run();
    void stop() { SetEvent(m_stop.get()); }
    void setDemand(const Demand &demand)
    {
        const std::lock_guard lock(m_mutex);
        m_demand = demand;
    }
    void frameArrived() { m_frameWaiting = false; }

private:
    // Receives device notifications from Windows on other threads
    class Watcher : public winrt::implements<Watcher, IMMNotificationClient>
    {
    public:
        explicit Watcher(std::shared_ptr<Thread> thread)
            : m_thread(std::move(thread))
        {
        }

        HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR id) override
        {
            if (flow == eRender && role == eMultimedia)
                m_thread->deviceChanged(QString::fromWCharArray(id != nullptr ? id : L""), Default);
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR id, DWORD state) override
        {
            m_thread->deviceChanged(QString::fromWCharArray(id), state == DEVICE_STATE_ACTIVE ? Active : Gone);
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR id) override
        {
            m_thread->deviceChanged(QString::fromWCharArray(id), Active);
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
        HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

    private:
        std::shared_ptr<Thread> m_thread;
    };

    enum Change { Default, Active, Gone };
    void deviceChanged(const QString &id, Change change);

    std::unique_ptr<Stream> open(IMMDeviceEnumerator *devices);
    winrt::com_ptr<IMMDevice> device(IMMDeviceEnumerator *devices);
    // Returns false if the capture should stop. Returns early if the devices change.
    bool wait(DWORD milliseconds) const;
    void setPlaying(bool playing);
    void tellFrame(bool audible);

    const QString m_source;
    const Receiver m_receiver;
    win::Handle m_stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    // Set if another device should be opened
    win::Handle m_changed{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
    win::Handle m_ready{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
    std::atomic<bool> m_frameWaiting = false;

    std::mutex m_mutex;
    Demand m_demand;
    // The ID of the open device, and whether it was opened as the default device
    QString m_id;
    bool m_isDefault = true;

    // Only the capture thread uses the members below
    Recent m_recent;
    int m_rate = 0;
    bool m_playing = false;
    bool m_missing = false;
    qint64 m_lastFrame = 0;
};

LoopbackCapture::LoopbackCapture(const QString &device, const Receiver &receiver)
    : m_thread(std::make_shared<Thread>(device, receiver))
{
    background::start([thread = m_thread] { thread->run(); });
}

LoopbackCapture::~LoopbackCapture()
{
    m_thread->stop();
}

void LoopbackCapture::setDemand(const Demand &demand)
{
    m_thread->setDemand(demand);
}

void LoopbackCapture::frameArrived()
{
    m_thread->frameArrived();
}

void LoopbackCapture::Thread::deviceChanged(const QString &id, Change change)
{
    {
        const std::lock_guard lock(m_mutex);
        const bool waits = m_isDefault && m_source != DEFAULT_DEVICE;
        const bool matters = change == Default ? m_isDefault && id != m_id : id == m_id || (change == Active && waits);
        if (!matters)
            return;
    }
    SetEvent(m_changed.get());
}

bool LoopbackCapture::Thread::wait(DWORD milliseconds) const
{
    const HANDLE events[] = {m_stop.get(), m_changed.get()};
    return WaitForMultipleObjects(DWORD(std::size(events)), events, FALSE, milliseconds) != WAIT_OBJECT_0;
}

void LoopbackCapture::Thread::run()
{
    const auto devices = winrt::create_instance<IMMDeviceEnumerator>(__uuidof(MMDeviceEnumerator));
    const auto watcher = winrt::make_self<Watcher>(shared_from_this());
    devices->RegisterEndpointNotificationCallback(watcher.get());
    const HANDLE events[] = {m_stop.get(), m_changed.get(), m_ready.get()};
    std::unique_ptr<Stream> stream;
    DWORD retry = FIRST_RETRY;
    ULONGLONG lastSound = 0;

    for (bool running = true; running;) {
        try {
            if (stream == nullptr) {
                stream = open(devices.get());
                // Restart the timer, so that switching the device doesn't count as silence
                lastSound = GetTickCount64();
            }
            const DWORD event = WaitForMultipleObjects(DWORD(std::size(events)), events, FALSE, stream->silence);
            if (event == WAIT_OBJECT_0) {
                running = false;
            } else if (event == WAIT_OBJECT_0 + 1) {
                stream.reset();
                retry = FIRST_RETRY;
            } else {
                if (event == WAIT_OBJECT_0 + 2) {
                    const bool audible = stream->read(m_recent);
                    retry = FIRST_RETRY;
                    if (audible) {
                        lastSound = GetTickCount64();
                        setPlaying(true);
                    }
                    tellFrame(audible);
                }
                if (GetTickCount64() - lastSound >= stream->silence)
                    setPlaying(false);
            }
        } catch (const UnknownFormat &format) {
            qCritical().noquote() << "The audio visualizer can't read the output device's sound:" << format.text;
            setPlaying(false);
            running = wait(INFINITE);
        } catch (const winrt::hresult_error &error) {
            // There is no device, it was disconnected, or an app uses it in exclusive mode
            if (stream != nullptr)
                qInfo().noquote() << "The audio visualizer lost the output device, it tries again:"
                                  << win::errorText(DWORD(error.code().value));
            stream.reset();
            setPlaying(false);
            running = wait(retry);
            retry = std::min(retry * 2, LAST_RETRY);
        }
    }
    devices->UnregisterEndpointNotificationCallback(watcher.get());
}

std::unique_ptr<Stream> LoopbackCapture::Thread::open(IMMDeviceEnumerator *devices)
{
    const winrt::com_ptr<IMMDevice> found = device(devices);
    auto stream = std::make_unique<Stream>(found, m_ready.get());
    m_recent = {};
    if (std::exchange(m_rate, stream->rate) != stream->rate)
        m_receiver.sampleRate(stream->rate);
    qInfo().noquote() << "The audio visualizer listens to" << audio::deviceName(found.get())
                      << u"(%1)"_s.arg(stream->describe());
    return stream;
}

winrt::com_ptr<IMMDevice> LoopbackCapture::Thread::device(IMMDeviceEnumerator *devices)
{
    winrt::com_ptr<IMMDevice> found;
    if (m_source != DEFAULT_DEVICE) {
        winrt::com_ptr<IMMDeviceCollection> all;
        UINT count = 0;
        winrt::check_hresult(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, all.put()));
        winrt::check_hresult(all->GetCount(&count));
        for (UINT i = 0; i < count && found == nullptr; ++i) {
            winrt::com_ptr<IMMDevice> device;
            if (SUCCEEDED(all->Item(i, device.put())) && audio::deviceName(device.get()) == m_source)
                found = device;
        }
        if (found == nullptr && !std::exchange(m_missing, true))
            qWarning().noquote() << "The audio visualizer found no output device" << m_source
                                 << "and listens to the default one";
        else if (found != nullptr)
            m_missing = false;
    }
    const bool isDefault = found == nullptr;
    if (isDefault)
        winrt::check_hresult(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, found.put()));
    const std::lock_guard lock(m_mutex);
    m_id = audio::deviceId(found.get());
    m_isDefault = isDefault;
    return found;
}

void LoopbackCapture::Thread::setPlaying(bool playing)
{
    if (playing == std::exchange(m_playing, playing))
        return;
    if (playing) {
        m_receiver.started();
    } else {
        m_recent = {};
        m_receiver.stopped();
    }
}

void LoopbackCapture::Thread::tellFrame(bool audible)
{
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    Demand demand;
    {
        const std::lock_guard lock(m_mutex);
        demand = m_demand;
    }
    if (!m_playing || !demand.channels || m_frameWaiting
        || now.QuadPart - m_lastFrame < frequency.QuadPart / demand.framerate)
        return;
    m_lastFrame = now.QuadPart;

    AudioSpectra spectra;
    // Don't calculate the spectrum for silence between sounds
    const auto add = [&](AudioChannel channel, const Spectrum::Window &window) {
        if (demand.channels.testFlag(channel))
            spectra.insert(channel, audible ? Spectrum::of(window) : Spectrum::Magnitudes{});
    };
    add(AudioChannel::Left, m_recent.left);
    add(AudioChannel::Right, m_recent.right);
    if (demand.channels.testFlag(AudioChannel::Average)) {
        Spectrum::Window average;
        std::ranges::transform(m_recent.left, m_recent.right, average.begin(),
                               [](double left, double right) { return (left + right) / 2; });
        add(AudioChannel::Average, average);
    }
    m_frameWaiting = true;
    m_receiver.frame(spectra);
}
