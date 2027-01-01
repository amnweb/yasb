#include "services/memory/memory_monitor.h"

#include "services/common/numbers.h"
#include "win/system/pdh.h"

#include <psapi.h>
#include <winternl.h>

namespace {

// Not included in the SDK. NtQuerySystemInformation returns this struct for SystemMemoryListInformation.
constexpr auto SystemMemoryListInformation = SYSTEM_INFORMATION_CLASS(80);
struct SYSTEM_MEMORY_LIST_INFORMATION
{
    SIZE_T ZeroPageCount;
    SIZE_T FreePageCount;
    SIZE_T ModifiedPageCount;
    SIZE_T ModifiedNoWritePageCount;
    SIZE_T BadPageCount;
    SIZE_T PageCountByPriority[8];
    SIZE_T RepurposedPageCountByPriority[8];
    SIZE_T ModifiedPageCountPageFile;
};

// The cached memory as shown in Task Manager: standby and modified pages
quint64 cachedPages(const PERFORMANCE_INFORMATION &performance)
{
    SYSTEM_MEMORY_LIST_INFORMATION list{};
    ULONG size = 0;
    if (NtQuerySystemInformation(SystemMemoryListInformation, &list, sizeof list, &size) != 0)
        return performance.SystemCache;
    quint64 pages = list.ModifiedPageCount;
    for (const SIZE_T standby : list.PageCountByPriority)
        pages += standby;
    return pages;
}

class MemoryReader
{
public:
    MemoryReading read()
    {
        MemoryReading reading;
        MEMORYSTATUSEX memory{.dwLength = sizeof memory};
        if (GlobalMemoryStatusEx(&memory)) {
            reading.total = memory.ullTotalPhys;
            reading.available = memory.ullAvailPhys;
        }
        PERFORMANCE_INFORMATION performance{.cb = sizeof performance};
        if (!GetPerformanceInfo(&performance, sizeof performance))
            return reading;
        reading.cached = cachedPages(performance) * performance.PageSize;
        if (performance.CommitLimit > performance.PhysicalTotal) {
            reading.swapTotal = quint64(performance.CommitLimit - performance.PhysicalTotal) * performance.PageSize;
            if (m_query.collect())
                reading.swapPercent = win::PdhQuery::value(m_swap).value_or(0);
        }
        return reading;
    }

private:
    win::PdhQuery m_query;
    PDH_HCOUNTER m_swap = m_query.add(u"\\Paging File(_Total)\\% Usage"_s);
};

Poller<MemoryReading> &poller()
{
    static Poller<MemoryReading> poller(
        [] { return [reader = std::make_shared<MemoryReader>()] { return reader->read(); }; });
    return poller;
}

QVariantMap toMap(const MemoryReading &reading)
{
    const quint64 used = reading.total - reading.available;
    const quint64 swapUsed = quint64(reading.swapPercent / 100 * double(reading.swapTotal));
    return {
        {u"virtual"_s,
         QVariantMap{
             {u"total"_s, reading.total},
             {u"available"_s, reading.available},
             {u"percent"_s, reading.total > 0 ? rounded(double(used) / double(reading.total) * 100) : 0.0},
             {u"used"_s, used},
             {u"free"_s, reading.available},
         }},
        {u"swap"_s,
         QVariantMap{
             {u"total"_s, reading.swapTotal},
             {u"used"_s, swapUsed},
             {u"free"_s, reading.swapTotal - std::min(swapUsed, reading.swapTotal)},
             {u"percent"_s, rounded(reading.swapPercent)},
         }},
        {u"cached_bytes"_s, reading.cached},
    };
}

} // namespace

MemoryMonitor::MemoryMonitor(QObject *parent)
    : QObject(parent)
    , m_data(toMap({}))
    , m_polling(this, poller(), 5000, 1000, [this](const MemoryReading &reading) {
        m_data = toMap(reading);
        emit dataChanged();
    })
{
}

void MemoryMonitor::setUpdateInterval(int interval)
{
    if (m_polling.setInterval(interval))
        emit updateIntervalChanged();
}
