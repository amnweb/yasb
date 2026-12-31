#include "services/cpu/cpu.h"

#include "services/common/numbers.h"
#include "win/system/pdh.h"

#include <QDebug>

namespace {

int physicalCores(int logicalCores)
{
    DWORD size = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &size);
    const auto buffer = std::make_unique<std::byte[]>(size);
    auto *first = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(buffer.get());
    if (size == 0 || !GetLogicalProcessorInformationEx(RelationProcessorCore, first, &size))
        return std::max(1, logicalCores / 2);
    int cores = 0;
    for (DWORD offset = 0; offset < size; ++cores)
        offset += reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(buffer.get() + offset)->Size;
    return cores;
}

double percent(PDH_HCOUNTER counter)
{
    return std::clamp(rounded(win::PdhQuery::value(counter).value_or(0)), 0.0, 100.0);
}

class CpuReader
{
public:
    CpuReader()
    {
        // Task Manager shows the processor time since Windows 11 24H2 and the utility in older versions
        QString usage = win::build() >= 26100 ? u"% Processor Time"_s : u"% Processor Utility"_s;
        m_total = m_query.add(u"\\Processor Information(_Total)\\"_s + usage);
        if (m_total == nullptr) {
            usage = u"% Processor Time"_s;
            m_total = m_query.add(u"\\Processor Information(_Total)\\"_s + usage);
        }
        if (m_total == nullptr)
            qWarning() << "Windows' CPU counters are missing. Running 'lodctr /r' as administrator can repair them.";

        SYSTEM_INFO system;
        GetSystemInfo(&system);
        m_reading.logicalCores = int(std::max<DWORD>(1, system.dwNumberOfProcessors));
        m_reading.physicalCores = physicalCores(m_reading.logicalCores);
        for (int core = 0; core < m_reading.logicalCores; ++core)
            m_cores.append(m_query.add(u"\\Processor Information(0,%1)\\%2"_s.arg(core).arg(usage)));
        m_performance = m_query.add(u"\\Processor Information(_Total)\\% Processor Performance"_s);
        const PDH_HCOUNTER frequency = m_query.add(u"\\Processor Information(_Total)\\Processor Frequency"_s);
        m_query.collect();
        m_reading.baseFrequency = win::PdhQuery::value(frequency).value_or(0);
    }

    CpuReading read()
    {
        const bool collected = m_query.collect();
        m_reading.percent = collected ? percent(m_total) : 0;
        // This is above 100% while the CPU boosts
        const double performance = win::PdhQuery::value(m_performance).value_or(0);
        m_reading.frequency = performance > 0 ? rounded(m_reading.baseFrequency * performance / 100)
                                              : m_reading.baseFrequency;
        m_reading.percentPerCore.clear();
        for (const PDH_HCOUNTER core : std::as_const(m_cores))
            m_reading.percentPerCore.append(collected ? percent(core) : 0);
        return m_reading;
    }

private:
    win::PdhQuery m_query;
    PDH_HCOUNTER m_total = nullptr;
    PDH_HCOUNTER m_performance = nullptr;
    QList<PDH_HCOUNTER> m_cores;
    CpuReading m_reading;
};

Poller<CpuReading> &poller()
{
    static Poller<CpuReading> poller(
        [] { return [reader = std::make_shared<CpuReader>()] { return reader->read(); }; });
    return poller;
}

QVariantMap toMap(const CpuReading &reading)
{
    return {
        {u"cores"_s, QVariantMap{{u"physical"_s, reading.physicalCores}, {u"total"_s, reading.logicalCores}}},
        {u"freq"_s, QVariantMap{{u"current"_s, reading.frequency}, {u"min"_s, 0.0}, {u"max"_s, reading.baseFrequency}}},
        {u"percent"_s,
         QVariantMap{{u"total"_s, reading.percent},
                     {u"core"_s, QVariantList(reading.percentPerCore.begin(), reading.percentPerCore.end())}}},
    };
}

} // namespace

CpuMonitor::CpuMonitor(QObject *parent)
    : QObject(parent)
    , m_data(toMap({}))
    , m_polling(this, poller(), 1000, 1000, [this](const CpuReading &reading) {
        m_data = toMap(reading);
        emit dataChanged();
    })
{
}

void CpuMonitor::setUpdateInterval(int interval)
{
    if (m_polling.setInterval(interval))
        emit updateIntervalChanged();
}
