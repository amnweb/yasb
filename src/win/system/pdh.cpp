#include "win/system/pdh.h"

#include <QDebug>

#include <pdhmsg.h>

win::PdhQuery::PdhQuery()
{
    if (const PDH_STATUS status = PdhOpenQueryW(nullptr, 0, &m_query); status != ERROR_SUCCESS) {
        qWarning().noquote() << u"Could not open Windows' performance counters (0x%1)"_s.arg(quint32(status), 8, 16,
                                                                                             u'0');
        m_query = nullptr;
    }
}

win::PdhQuery::~PdhQuery()
{
    if (m_query != nullptr)
        PdhCloseQuery(m_query);
}

PDH_HCOUNTER win::PdhQuery::add(const QString &path)
{
    PDH_HCOUNTER counter = nullptr;
    if (m_query == nullptr || PdhAddEnglishCounterW(m_query, wide(path), 0, &counter) != ERROR_SUCCESS)
        return nullptr;
    return counter;
}

bool win::PdhQuery::collect()
{
    return m_query != nullptr && PdhCollectQueryData(m_query) == ERROR_SUCCESS;
}

std::optional<double> win::PdhQuery::value(PDH_HCOUNTER counter)
{
    PDH_FMT_COUNTERVALUE value;
    if (counter == nullptr || PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE, nullptr, &value) != ERROR_SUCCESS
        || value.CStatus != PDH_CSTATUS_VALID_DATA)
        return std::nullopt;
    return value.doubleValue;
}

QList<std::pair<QString, double>> win::PdhQuery::values(PDH_HCOUNTER counter)
{
    DWORD size = 0, count = 0;
    if (counter == nullptr
        || PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &size, &count, nullptr) != PDH_STATUS(PDH_MORE_DATA))
        return {};
    // The names are stored in the same buffer after the items
    const auto buffer = std::make_unique<std::byte[]>(size);
    const auto *items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(buffer.get());
    if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &size, &count,
                                     reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(buffer.get()))
        != ERROR_SUCCESS)
        return {};
    QList<std::pair<QString, double>> result;
    result.reserve(count);
    for (DWORD index = 0; index < count; ++index) {
        const DWORD status = items[index].FmtValue.CStatus;
        if (status == PDH_CSTATUS_VALID_DATA || status == PDH_CSTATUS_NEW_DATA)
            result.emplace_back(QString::fromWCharArray(items[index].szName), items[index].FmtValue.doubleValue);
    }
    return result;
}
