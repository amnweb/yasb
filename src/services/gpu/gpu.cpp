#include "services/gpu/gpu.h"

#include "services/common/numbers.h"
#include "win/system/pdh.h"

#include <QDebug>

#include <dxgi.h>
#include <winrt/base.h>

#include <atomic>

namespace {

constexpr UINT NVIDIA = 0x10DE, AMD = 0x1002, MICROSOFT = 0x1414;
constexpr int MOST_GPUS = 64;

// A bit for the index of every GPU shown by a widget. Only the drivers of these GPUs are used, because a request can
// wake up a sleeping GPU.
std::atomic<quint64> watched = 0;
// The GPU index of every widget. Only used on the GUI thread.
QHash<const GpuMonitor *, int> monitors;

// Returns whether the set of GPUs has changed
bool updateWatched()
{
    quint64 indices = 0;
    for (const int index : std::as_const(monitors)) {
        if (index < MOST_GPUS)
            indices |= 1ULL << index;
    }
    return watched.exchange(indices) != indices;
}

struct Gpu
{
    GpuReading reading;
    // In the format of the performance counters, for example luid_0x00000000_0x0000d1f7
    QString luid;
    UINT vendor = 0;
    NvidiaSensors::Device nvidia = nullptr;
    int amd = -1;
};

QList<Gpu> listGpus()
{
    QList<Gpu> gpus;
    winrt::com_ptr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.put())))) {
        qWarning() << "Could not list the GPUs";
        return gpus;
    }
    winrt::com_ptr<IDXGIAdapter1> adapter;
    for (UINT index = 0; factory->EnumAdapters1(index, adapter.put()) != DXGI_ERROR_NOT_FOUND; ++index) {
        DXGI_ADAPTER_DESC1 description{};
        const bool described = adapter != nullptr && SUCCEEDED(adapter->GetDesc1(&description));
        adapter = nullptr;
        // Skip the software renderer from Microsoft
        if (!described || description.VendorId == MICROSOFT)
            continue;
        Gpu gpu;
        gpu.reading.name = QString::fromWCharArray(description.Description).trimmed();
        gpu.reading.memoryTotal = description.DedicatedVideoMemory;
        gpu.reading.sharedTotal = description.SharedSystemMemory;
        gpu.luid = u"luid_0x%1_0x%2"_s.arg(quint32(description.AdapterLuid.HighPart), 8, 16, u'0')
                       .arg(description.AdapterLuid.LowPart, 8, 16, u'0');
        gpu.vendor = description.VendorId;
        gpus.append(gpu);
    }
    return gpus;
}

// The part of a counter name that starts with luid_, in lowercase
QString fromLuid(const QString &name)
{
    return name.sliced(std::max<qsizetype>(0, name.indexOf(u"luid_"_s, 0, Qt::CaseInsensitive))).toLower();
}

class GpuReader
{
public:
    GpuReader()
    {
        m_query.collect();
        // DXGI also lists adapters without performance counters
        QSet<QString> counted;
        for (const PDH_HCOUNTER counter : {m_utilization, m_dedicated}) {
            for (const auto &[name, value] : win::PdhQuery::values(counter))
                counted.insert(luidOf(fromLuid(name)));
        }
        for (Gpu gpu : listGpus()) {
            if (!counted.contains(gpu.luid))
                continue;
            gpu.reading.index = int(m_gpus.size());
            m_gpus.append(gpu);
        }
    }

    QList<GpuReading> read()
    {
        const quint64 indices = watched;
        for (int index = 0; index < MOST_GPUS; ++index) {
            const quint64 bit = 1ULL << index;
            if ((indices & bit) == 0 || (m_known & bit) != 0)
                continue;
            m_known |= bit;
            if (index < m_gpus.size())
                findDriver(m_gpus[index]);
            else if (m_gpus.isEmpty())
                qWarning() << "Windows knows of no GPU in this PC";
            else
                qWarning().noquote() << u"There is no GPU %1, as the last one is %2"_s.arg(index).arg(m_gpus.size()
                                                                                                      - 1);
        }
        if (!m_query.collect())
            return {};

        // Calculated like in Task Manager: add up the usage of all processes for each engine, then use the busiest
        // engine
        QHash<QString, double> engines, utilization;
        for (const auto &[name, value] : win::PdhQuery::values(m_utilization))
            engines[fromLuid(name)] += value;
        for (auto engine = engines.begin(); engine != engines.end(); ++engine) {
            double &busiest = utilization[luidOf(engine.key())];
            busiest = std::max(busiest, engine.value());
        }
        const auto dedicated = memory(m_dedicated), shared = memory(m_shared);

        QList<GpuReading> readings;
        for (const Gpu &gpu : std::as_const(m_gpus)) {
            if (gpu.reading.index >= MOST_GPUS || (indices & 1ULL << gpu.reading.index) == 0)
                continue;
            GpuReading reading = gpu.reading;
            reading.utilization = std::min(100.0, rounded(utilization.value(gpu.luid)));
            reading.memoryUsed = dedicated.value(gpu.luid);
            reading.sharedUsed = shared.value(gpu.luid);
            if (gpu.nvidia != nullptr)
                reading.sensors = m_nvidia->read(gpu.nvidia);
            else if (gpu.amd >= 0)
                reading.sensors = m_amd->read(gpu.amd);
            readings.append(reading);
        }
        return readings;
    }

private:
    // Removes everything after the LUID from a name such as luid_0x00000000_0x0000d1f7_phys_0_eng_0_engtype_3d
    static QString luidOf(const QString &name) { return name.section(u'_', 0, 2); }

    static QHash<QString, quint64> memory(PDH_HCOUNTER counter)
    {
        QHash<QString, quint64> used;
        for (const auto &[name, value] : win::PdhQuery::values(counter))
            used.insert(luidOf(fromLuid(name)), quint64(value));
        return used;
    }

    void findDriver(Gpu &gpu)
    {
        if (gpu.vendor == NVIDIA) {
            if (m_nvidia == nullptr)
                m_nvidia = std::make_unique<NvidiaSensors>();
            gpu.nvidia = m_nvidia->device(gpu.reading.name);
            if (const quint64 total = gpu.nvidia != nullptr ? m_nvidia->memory(gpu.nvidia) : 0)
                gpu.reading.memoryTotal = total;
        } else if (gpu.vendor == AMD) {
            if (m_amd == nullptr)
                m_amd = std::make_unique<AmdSensors>();
            // The driver doesn't report a LUID, but its adapters are in the same order
            const auto position = std::count_if(m_gpus.cbegin(), m_gpus.cbegin() + gpu.reading.index,
                                                [](const Gpu &other) { return other.vendor == AMD; });
            gpu.amd = m_amd->adapters().value(position, -1);
        }
    }

    win::PdhQuery m_query;
    PDH_HCOUNTER m_utilization = m_query.add(u"\\GPU Engine(*)\\Utilization Percentage"_s);
    PDH_HCOUNTER m_dedicated = m_query.add(u"\\GPU Adapter Memory(*)\\Dedicated Usage"_s);
    PDH_HCOUNTER m_shared = m_query.add(u"\\GPU Adapter Memory(*)\\Shared Usage"_s);
    QList<Gpu> m_gpus;
    // The GPUs whose driver has already been searched
    quint64 m_known = 0;
    std::unique_ptr<NvidiaSensors> m_nvidia;
    std::unique_ptr<AmdSensors> m_amd;
};

Poller<QList<GpuReading>> &poller()
{
    static Poller<QList<GpuReading>> poller(
        [] { return [reader = std::make_shared<GpuReader>()] { return reader->read(); }; });
    return poller;
}

QVariantMap toMap(const GpuReading &reading)
{
    return {
        {u"index"_s, reading.index},
        {u"name"_s, reading.name},
        {u"utilization"_s, reading.utilization},
        {u"mem_total"_s, reading.memoryTotal},
        {u"mem_used"_s, reading.memoryUsed},
        {u"mem_free"_s, reading.memoryTotal - std::min(reading.memoryUsed, reading.memoryTotal)},
        {u"mem_shared_total"_s, reading.sharedTotal},
        {u"mem_shared_used"_s, reading.sharedUsed},
        {u"temp"_s, reading.sensors.temperature},
        {u"fan_speed"_s, reading.sensors.fan},
        {u"power_draw"_s, reading.sensors.power},
    };
}

} // namespace

GpuMonitor::GpuMonitor(QObject *parent)
    : QObject(parent)
    , m_data(toMap({}))
    , m_polling(this, poller(), 2000, 2000, [this](const QList<GpuReading> &gpus) { show(gpus); })
{
    // Wait until QML has set gpuIndex
    QTimer::singleShot(0, this, [this] { watch(); });
}

GpuMonitor::~GpuMonitor()
{
    monitors.remove(this);
    updateWatched();
}

void GpuMonitor::watch()
{
    monitors.insert(this, m_gpuIndex);
    if (updateWatched())
        poller().readNow();
}

void GpuMonitor::show(const QList<GpuReading> &gpus)
{
    const auto gpu = std::find_if(gpus.begin(), gpus.end(),
                                  [this](const GpuReading &reading) { return reading.index == m_gpuIndex; });
    const bool available = gpu != gpus.end();
    if (available) {
        m_data = toMap(*gpu);
        emit dataChanged();
    }
    if (available != m_available) {
        m_available = available;
        emit availableChanged();
    }
}

void GpuMonitor::setGpuIndex(int index)
{
    index = std::max(0, index);
    if (index == m_gpuIndex)
        return;
    m_gpuIndex = index;
    emit gpuIndexChanged();
    watch();
}

void GpuMonitor::setUpdateInterval(int interval)
{
    if (m_polling.setInterval(interval))
        emit updateIntervalChanged();
}
