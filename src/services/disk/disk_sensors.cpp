#include "services/disk/disk_sensors.h"

#include <QtEndian>

#include <nvme.h>
#include <winioctl.h>

#include <cstddef>
#include <numeric>

namespace {

constexpr int LOG_SIZE = 512;
constexpr int SECTOR = 512;
constexpr qint64 GIB = 1024LL * 1024 * 1024;

// The device statistics log and its pages
constexpr DWORD STATISTICS_LOG = 0x04;
constexpr quint8 GENERAL_PAGE = 0x01;
constexpr quint8 SOLID_STATE_PAGE = 0x07;
constexpr quint8 SUPPORTED_AND_VALID = 0xC0;

constexpr quint8 SMART_TEMPERATURE = 194;
// 246 is used by Micron and Crucial
constexpr quint8 SMART_WRITTEN[] = {241, 246};
constexpr qint64 SMART_WRITTEN_UNITS[] = {SECTOR, 32 * 1024 * 1024, GIB};
// Some disks only store the lower 32 bits of the written sectors in this log
constexpr qint64 WRITTEN_WRAP = (1LL << 32) * SECTOR;
constexpr qint64 WRITTEN_TOLERANCE = GIB;

quint64 number(const QByteArray &data, qsizetype offset, int size)
{
    quint64 value = 0;
    for (int byte = size - 1; byte >= 0; --byte)
        value = value << 8 | quint8(data[offset + byte]);
    return value;
}

// Whether the page is the expected one and contains a valid value at offset. Every statistic has 8 bytes, with the
// flags in the last one.
bool hasStatistic(const QByteArray &page, quint8 number, qsizetype offset)
{
    return page.size() == LOG_SIZE && quint8(page[2]) == number
           && (quint8(page[offset + 7]) & SUPPORTED_AND_VALID) == SUPPORTED_AND_VALID;
}

template<typename Struct>
Struct as(const QByteArray &data)
{
    Struct value{};
    memcpy(&value, data.constData(), std::min<size_t>(sizeof value, size_t(data.size())));
    return value;
}

template<typename Struct>
QByteArray bytes(const Struct &value)
{
    return {reinterpret_cast<const char *>(&value), sizeof value};
}

QByteArray askLog(HANDLE device, STORAGE_PROTOCOL_TYPE protocol, DWORD type, DWORD log, DWORD page = 0)
{
    STORAGE_PROPERTY_QUERY query{.PropertyId = StorageDeviceProtocolSpecificProperty,
                                 .QueryType = PropertyStandardQuery};
    const STORAGE_PROTOCOL_SPECIFIC_DATA request{
        .ProtocolType = protocol,
        .DataType = type,
        .ProtocolDataRequestValue = log,
        .ProtocolDataRequestSubValue = page,
        .ProtocolDataOffset = sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA),
        .ProtocolDataLength = LOG_SIZE,
    };
    const QByteArray question = bytes(query).first(offsetof(STORAGE_PROPERTY_QUERY, AdditionalParameters))
                                + bytes(request) + QByteArray(LOG_SIZE, '\0');
    const QByteArray answer = disk::ask(device, IOCTL_STORAGE_QUERY_PROPERTY, question, DWORD(question.size()));
    if (answer.size() < qsizetype(sizeof(STORAGE_PROTOCOL_DATA_DESCRIPTOR)))
        return {};
    const auto data = as<STORAGE_PROTOCOL_DATA_DESCRIPTOR>(answer).ProtocolSpecificData;
    return answer.mid(qsizetype(offsetof(STORAGE_PROTOCOL_DATA_DESCRIPTOR, ProtocolSpecificData))
                          + data.ProtocolDataOffset,
                      data.ProtocolDataLength);
}

QByteArray askStatistics(HANDLE device, DWORD page)
{
    return askLog(device, ProtocolTypeAta, AtaDataTypeLogPage, STATISTICS_LOG, page);
}

} // namespace

std::pair<QString, int> disk::parseModel(const QByteArray &descriptor)
{
    if (descriptor.size() < qsizetype(sizeof(STORAGE_DEVICE_DESCRIPTOR)))
        return {QString(), 0};
    const auto header = as<STORAGE_DEVICE_DESCRIPTOR>(descriptor);
    QStringList parts;
    for (const DWORD offset : {header.VendorIdOffset, header.ProductIdOffset}) {
        if (offset == 0 || offset >= DWORD(descriptor.size()))
            continue;
        const QByteArray rest = descriptor.sliced(offset);
        const qsizetype end = rest.indexOf('\0');
        if (const QString text = QString::fromLatin1(end < 0 ? rest : rest.first(end)).trimmed(); !text.isEmpty())
            parts.append(text);
    }
    return {parts.join(u' '), header.BusType};
}

// The constant in the SDK is 0x8000 as an int, which is never equal to a SHORT
constexpr SHORT NOT_REPORTED = std::numeric_limits<SHORT>::min();

std::pair<int, int> disk::parseTemperature(const QByteArray &descriptor)
{
    if (descriptor.size() < qsizetype(sizeof(STORAGE_TEMPERATURE_DATA_DESCRIPTOR)))
        return {UNKNOWN, UNKNOWN};
    const auto data = as<STORAGE_TEMPERATURE_DATA_DESCRIPTOR>(descriptor);
    if (data.InfoCount == 0 || data.TemperatureInfo[0].Temperature == NOT_REPORTED)
        return {UNKNOWN, UNKNOWN};
    return {data.TemperatureInfo[0].Temperature, data.WarningTemperature > 0 ? data.WarningTemperature : UNKNOWN};
}

int disk::parseNvmeHealth(const QByteArray &log)
{
    // Byte 5 contains the used percentage, which can be more than 100
    return log.size() == LOG_SIZE ? std::max(0, 100 - quint8(log[5])) : UNKNOWN;
}

qint64 disk::parseNvmeWritten(const QByteArray &log)
{
    // In units of 1000 sectors with 512 bytes
    return log.size() == LOG_SIZE ? qint64(number(log, 48, 8)) * 512'000 : UNKNOWN;
}

qint64 disk::parseNvmePowerOn(const QByteArray &log)
{
    return log.size() == LOG_SIZE ? qint64(number(log, 128, 8)) : UNKNOWN;
}

disk::Smart disk::parseSmart(const QByteArray &table)
{
    // The sum of all bytes in a SMART table is 0
    const auto sum = std::accumulate(table.begin(), table.end(), 0U,
                                     [](unsigned total, char byte) { return total + quint8(byte); });
    if (table.size() != LOG_SIZE || (sum & 0xFF) != 0)
        return {};
    Smart smart;
    // After 2 bytes for the version, there are 30 attributes with 12 bytes each. Unused ones have the ID 0.
    for (int start = 2; start < 2 + 30 * 12; start += 12) {
        if (table[start] != '\0')
            smart.insert(quint8(table[start]), number(table, start + 5, 6));
    }
    return smart;
}

int disk::parseSmartTemperature(const Smart &smart)
{
    // The other bytes can contain the lowest and highest temperature
    const int temperature = int(smart.value(SMART_TEMPERATURE) & 0xFF);
    return temperature != 0 ? temperature : UNKNOWN;
}

int disk::parseAtaHealth(const QByteArray &page)
{
    return hasStatistic(page, SOLID_STATE_PAGE, 8) ? std::max(0, 100 - quint8(page[8])) : UNKNOWN;
}

qint64 disk::parseAtaPowerOn(const QByteArray &page)
{
    return hasStatistic(page, GENERAL_PAGE, 16) ? qint64(number(page, 16, 4)) : UNKNOWN;
}

qint64 disk::parseAtaWritten(const Smart &smart, const QByteArray &page)
{
    if (!hasStatistic(page, GENERAL_PAGE, 24))
        return UNKNOWN;
    const qint64 logged = qint64(number(page, 24, 6)) * SECTOR;
    qint64 written = UNKNOWN, closest = WRITTEN_TOLERANCE;
    for (const quint8 attribute : SMART_WRITTEN) {
        const auto found = smart.find(attribute);
        if (found == smart.end())
            continue;
        for (const qint64 unit : SMART_WRITTEN_UNITS) {
            // This is more than any disk can write, so the unit is different
            if (*found > quint64(std::numeric_limits<qint64>::max() / 2 / unit))
                continue;
            const qint64 total = qint64(*found) * unit;
            const qint64 ahead = ((total - logged) % WRITTEN_WRAP + WRITTEN_WRAP) % WRITTEN_WRAP;
            const qint64 apart = std::min(ahead, WRITTEN_WRAP - ahead);
            if (total + WRITTEN_TOLERANCE >= logged && apart <= closest) {
                written = total;
                closest = apart;
            }
        }
    }
    return written;
}

QByteArray disk::ask(HANDLE device, DWORD code, const QByteArray &question, DWORD size)
{
    QByteArray answer(size, '\0');
    DWORD returned = 0;
    if (!DeviceIoControl(device, code, question.isEmpty() ? nullptr : const_cast<char *>(question.constData()),
                         DWORD(question.size()), answer.data(), size, &returned, nullptr))
        return {};
    return answer.first(returned);
}

QByteArray disk::askProperty(HANDLE device, int property)
{
    const STORAGE_PROPERTY_QUERY query{.PropertyId = STORAGE_PROPERTY_ID(property), .QueryType = PropertyStandardQuery};
    return ask(device, IOCTL_STORAGE_QUERY_PROPERTY, bytes(query), 1024);
}

QString disk::typeName(HANDLE device, int bus)
{
    switch (bus) {
    case BusTypeNvme:
        return u"NVMe"_s;
    case BusTypeUsb:
        return u"USB"_s;
    case BusTypeSd:
    case BusTypeMmc:
        return u"SD"_s;
    }
    const QByteArray answer = askProperty(device, StorageDeviceSeekPenaltyProperty);
    if (answer.size() < qsizetype(offsetof(DEVICE_SEEK_PENALTY_DESCRIPTOR, IncursSeekPenalty) + 1))
        return {};
    return as<DEVICE_SEEK_PENALTY_DESCRIPTOR>(answer).IncursSeekPenalty ? u"HDD"_s : u"SSD"_s;
}

disk::Sensors disk::readSensors(HANDLE device, int bus)
{
    Sensors sensors;
    std::tie(sensors.temperature,
             sensors.temperatureLimit) = parseTemperature(askProperty(device, StorageDeviceTemperatureProperty));
    if (bus == BusTypeNvme) {
        const QByteArray log = askLog(device, ProtocolTypeNvme, NVMeDataTypeLogPage, NVME_LOG_PAGE_HEALTH_INFO);
        sensors.health = parseNvmeHealth(log);
        sensors.written = parseNvmeWritten(log);
        sensors.powerOn = parseNvmePowerOn(log);
        return sensors;
    }
    Smart smart;
    if (sensors.temperature == UNKNOWN || bus == BusTypeSata) {
        const QByteArray answer = ask(device, IOCTL_STORAGE_PREDICT_FAILURE, {}, sizeof(STORAGE_PREDICT_FAILURE));
        smart = parseSmart(answer.mid(offsetof(STORAGE_PREDICT_FAILURE, VendorSpecific)));
    }
    if (sensors.temperature == UNKNOWN)
        sensors.temperature = parseSmartTemperature(smart);
    sensors.health = parseAtaHealth(askStatistics(device, SOLID_STATE_PAGE));
    if (bus == BusTypeSata) {
        const QByteArray page = askStatistics(device, GENERAL_PAGE);
        sensors.written = parseAtaWritten(smart, page);
        sensors.powerOn = parseAtaPowerOn(page);
    }
    return sensors;
}
