#include "services/battery/battery_records.h"

#include "core/background.h"
#include "icons/icon_source.h"
#include "services/common/numbers.h"
#include "win/system/process.h"

#include <QDateTime>
#include <QMap>
#include <QRegularExpression>

#include <cmath>

namespace {

// Undocumented functions of srumapi.dll, the System Resource Usage Monitor
struct Field
{
    DWORD id;
    DWORD type;
    quint64 value;
    const void *data;
};
struct Record
{
    SYSTEMTIME time;
    DWORD flags;
    LPCWSTR app;
    DWORD userSize;
    const void *user;
    DWORD fieldCount;
    const Field *fields;
};
struct RecordSet
{
    DWORD count;
    const Record *records;
};
constexpr DWORD CHARGE = 4, CHARGE_FLAGS = 4, ENERGY = 7, ENERGY_FLAGS = 1;
constexpr DWORD CHARGE_TIME = 0, CHARGE_STATE = 1, CHARGE_FULL_CAPACITY = 3, CHARGE_CAPACITY = 4;
constexpr DWORD ENERGY_ON_BATTERY = 0x1;

using Query = DWORD(WINAPI *)(DWORD provider, const SYSTEMTIME *start, const SYSTEMTIME *end, DWORD flags,
                              const RecordSet **set);
using FreeSet = void(WINAPI *)(const RecordSet *set);
// The energy values are stored inside the record
using ReadEnergy = DWORD(WINAPI *)(const Record *record, DWORD *state, DWORD *components, DWORD *count,
                                   const quint64 **energies);

template<typename Function>
Function function(const char *name)
{
    static const HMODULE library = LoadLibraryExW(L"srumapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto found = library != nullptr ? GetProcAddress(library, name) : nullptr;
    if (found == nullptr)
        throw background::Failure{u"This version of Windows keeps no battery history."_s};
    return reinterpret_cast<Function>(reinterpret_cast<void *>(found));
}

// 1970 in units of 100 ns since 1601
constexpr quint64 UNIX_EPOCH = 116444736000000000;
// Windows records the level at least once per hour while the PC is running. After a longer gap, it was turned off.
constexpr quint64 LONGEST_GAP = 61ULL * 60 * 10'000'000;
// Apps with less than this would be shown as 0.0
constexpr double LEAST_PERCENT = 0.05;

SYSTEMTIME systemTime(const QDateTime &time)
{
    const QDate date = time.date();
    const QTime clock = time.time();
    return {.wYear = WORD(date.year()),
            .wMonth = WORD(date.month()),
            .wDay = WORD(date.day()),
            .wHour = WORD(clock.hour()),
            .wMinute = WORD(clock.minute()),
            .wSecond = WORD(clock.second())};
}

template<typename Each>
void forEachRecord(DWORD provider, DWORD flags, int hours, Each each)
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const SYSTEMTIME start = systemTime(now.addSecs(-3600LL * hours)), end = systemTime(now);
    const RecordSet *set = nullptr;
    const auto freeSet = function<FreeSet>("SruFreeRecordSet");
    if (const DWORD result = function<Query>("SruQueryStats")(provider, &start, &end, flags, &set);
        result != ERROR_SUCCESS)
        throw std::runtime_error(win::errorText(result).toLocal8Bit().toStdString());
    // There are no records
    if (set == nullptr)
        return;
    const std::unique_ptr<const RecordSet, FreeSet> owner(set, freeSet);
    for (DWORD index = 0; index < set->count; ++index)
        each(set->records[index]);
}

// Maps device names to drive letters
QHash<QString, QString> driveLetters()
{
    QHash<QString, QString> letters;
    const DWORD drives = GetLogicalDrives();
    for (int index = 0; index < 26; ++index) {
        const QString letter = QChar(u'A' + index) + u":"_s;
        wchar_t device[MAX_PATH];
        if ((drives & 1U << index) != 0 && QueryDosDeviceW(win::wide(letter), device, DWORD(std::size(device))) != 0)
            letters.insert(QString::fromWCharArray(device), letter);
    }
    return letters;
}

struct AppInfo
{
    QString name;
    // A URL
    QString icon;
};

// Finds the app for an entry of Windows: the full name of a package or the device path of a program
AppInfo describe(const QString &id, const QHash<QString, QString> &drives)
{
    const QStringList parts = id.split(u'_');
    if (parts.size() == 5 && !id.contains(u'\\')) {
        const win::PackageApp app = win::packageApp(parts[0] + u'_' + parts[4]);
        return {app.name.isEmpty() ? parts[0] : app.name,
                app.appId.isEmpty() ? QString() : IconSource::app(app.appId).url(0)};
    }
    // For services, the group and name are appended, for example svchost.exe [UnistackSvcGroup] [CDPUserSvc]
    static const QRegularExpression service(uR"( \[[^\\]*\]$)"_s);
    const QString path = QString(id).remove(service);
    const QString file = path.section(u'\\', -1);
    // For example \Device\HarddiskVolume3\Windows\explorer.exe
    const QString drive = drives.value(path.section(u'\\', 0, 2));
    if (drive.isEmpty())
        return {file, {}};
    const QString program = drive + u'\\' + path.section(u'\\', 3);
    const QString name = win::fileVersionString(program, u"FileDescription"_s);
    return {name.isEmpty() ? file : name, IconSource::file(program).url(0)};
}

} // namespace

QVariantList battery::toLevels(QList<ChargeRecord> records)
{
    std::ranges::stable_sort(records, {}, &ChargeRecord::time);
    QVariantList levels;
    for (qsizetype index = 0; index < records.size(); ++index) {
        const ChargeRecord &record = records[index];
        const ChargeRecord *next = index + 1 < records.size() ? &records[index + 1] : nullptr;
        // 1 and 2 mean active, 3 and 4 standby. Odd values mean plugged in. The previous state is 0 after the PC was
        // started or woken up.
        const quint64 state = record.state >> 8;
        const bool wentOff = next != nullptr && ((next->state & 0xFF) == 0 || next->time - record.time > LONGEST_GAP);
        levels.append(QVariantMap{
            {u"stamp"_s, qint64(record.time - UNIX_EPOCH) / 10000},
            {u"percent"_s,
             std::min(100, int(std::lround(double(record.capacity) / double(record.fullCapacity) * 100)))},
            {u"pluggedIn"_s, state % 2 == 1},
            {u"state"_s, wentOff      ? u"off"_s
                         : state <= 2 ? u"active"_s
                                      : u"standby"_s},
        });
    }
    return levels;
}

QVariantList battery::readLevels(int hours)
{
    QList<ChargeRecord> records;
    forEachRecord(CHARGE, CHARGE_FLAGS, hours, [&](const Record &record) {
        QHash<DWORD, quint64> values;
        for (DWORD index = 0; index < record.fieldCount; ++index) {
            const Field &field = record.fields[index];
            // For type 0, only the lower half contains data
            values.insert(field.id, field.type != 0 ? field.value : field.value & 0xFFFFFFFF);
        }
        if (values.value(CHARGE_FULL_CAPACITY) != 0)
            records.append({values.value(CHARGE_TIME), values.value(CHARGE_STATE), values.value(CHARGE_CAPACITY),
                            values.value(CHARGE_FULL_CAPACITY)});
    });
    return toLevels(records);
}

QVariantList battery::readApps(int hours, bool includePluggedIn)
{
    const auto readEnergy = function<ReadEnergy>("SruRetrieveEnergyRecord");
    QHash<QString, quint64> used;
    quint64 total = 0;
    forEachRecord(ENERGY, ENERGY_FLAGS, hours, [&](const Record &record) {
        DWORD state = 0, components = 0, count = 0;
        const quint64 *energies = nullptr;
        if (readEnergy(&record, &state, &components, &count, &energies) != ERROR_SUCCESS
            || (!includePluggedIn && (state & ENERGY_ON_BATTERY) == 0))
            return;
        quint64 &app = used[record.app != nullptr ? QString::fromWCharArray(record.app) : QString()];
        for (DWORD index = 0; index < count; ++index) {
            app += energies[index];
            total += energies[index];
        }
    });
    if (total == 0)
        return {};

    struct App
    {
        QString name;
        double percent = 0;
        QString icon;
    };
    // Group by name, because every version of an app has a different ID. Use the icon of the version with the highest
    // usage.
    QList<std::pair<QString, quint64>> byUse(used.constKeyValueBegin(), used.constKeyValueEnd());
    std::ranges::sort(byUse, std::greater(), &std::pair<QString, quint64>::second);
    const QHash<QString, QString> drives = driveLetters();
    QList<App> apps;
    for (const auto &[id, energy] : std::as_const(byUse)) {
        const double percent = double(energy) / double(total) * 100;
        if (percent < LEAST_PERCENT)
            break;
        const AppInfo info = describe(id, drives);
        auto app = std::ranges::find(apps, info.name, &App::name);
        if (app == apps.end()) {
            apps.append({info.name, 0, info.icon});
            app = apps.end() - 1;
        }
        app->percent += percent;
    }
    std::ranges::stable_sort(apps, std::greater(), [](const App &app) { return rounded(app.percent); });
    QVariantList result;
    for (const App &app : std::as_const(apps))
        result.append(QVariantMap{{u"name"_s, app.name}, {u"percent"_s, rounded(app.percent)}, {u"icon"_s, app.icon}});
    return result;
}
