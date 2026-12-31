#pragma once

#include "win/windows.h"

#include <QList>
#include <QString>

#include <pdh.h>

#include <optional>
#include <utility>

namespace win {

// A set of Windows performance counters that are read together
class PdhQuery
{
public:
    PdhQuery();
    ~PdhQuery();
    Q_DISABLE_COPY_MOVE(PdhQuery)

    // Adds a counter by its English path. Returns null if this version of Windows doesn't have it. The counter belongs
    // to the query.
    PDH_HCOUNTER add(const QString &path);
    // Returns whether there are new values. Rates are available after the second call.
    bool collect();

    static std::optional<double> value(PDH_HCOUNTER counter);
    // The values of all instances for a counter with a * in its path
    static QList<std::pair<QString, double>> values(PDH_HCOUNTER counter);

private:
    PDH_HQUERY m_query = nullptr;
};

} // namespace win
