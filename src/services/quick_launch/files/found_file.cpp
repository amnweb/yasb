#include "services/quick_launch/files/found_file.h"

#include "win/windows.h"

namespace {

// FILETIME is in units of 100 ns since 1601
QDateTime toDateTime(const FILETIME &time)
{
    static const QDateTime start(QDate(1601, 1, 1), QTime(0, 0), QTimeZone::UTC);
    const qint64 ticks = (qint64(time.dwHighDateTime) << 32) | time.dwLowDateTime;
    return start.addMSecs(ticks / 10'000).toLocalTime();
}

} // namespace

std::optional<FileTimes> fileTimes(const QString &path)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(win::wide(u"\\\\?\\"_s + path), GetFileExInfoStandard, &data))
        return std::nullopt;
    return FileTimes{toDateTime(data.ftCreationTime), toDateTime(data.ftLastWriteTime)};
}
