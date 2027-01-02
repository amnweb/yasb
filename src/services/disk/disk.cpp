#include "services/disk/disk.h"

#include "services/common/numbers.h"
#include "win/system/pdh.h"

#include <winioctl.h>

#include <chrono>

namespace {

using Clock = std::chrono::steady_clock;

constexpr auto SENSORS_INTERVAL = std::chrono::minutes(1);

struct CloseDevice
{
    using pointer = HANDLE;
    void operator()(HANDLE handle) const { CloseHandle(handle); }
};
using Device = std::unique_ptr<HANDLE, CloseDevice>;

Device openDevice(const QString &path)
{
    // Open the device without access rights. This is enough for queries and doesn't require administrator rights.
    const HANDLE handle = CreateFileW(win::wide(path), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                                      nullptr);
    return Device(handle == INVALID_HANDLE_VALUE ? nullptr : handle);
}

std::optional<DWORD> diskNumber(QChar letter)
{
    const Device volume = openDevice(u"\\\\.\\%1:"_s.arg(letter));
    if (volume == nullptr)
        return std::nullopt;
    const QByteArray answer = disk::ask(volume.get(), IOCTL_STORAGE_GET_DEVICE_NUMBER, {},
                                        sizeof(STORAGE_DEVICE_NUMBER));
    if (answer.size() < qsizetype(sizeof(STORAGE_DEVICE_NUMBER)))
        return std::nullopt;
    return reinterpret_cast<const STORAGE_DEVICE_NUMBER *>(answer.constData())->DeviceNumber;
}

struct Disk
{
    QString model;
    QString type;
    disk::Sensors sensors;
};

class DiskReader
{
public:
    DiskReader()
    {
        // Prevents a message box for card readers without a card
        SetThreadErrorMode(SEM_FAILCRITICALERRORS, nullptr);
    }

    QList<DriveReading> read()
    {
        const bool collected = m_query.collect();
        const auto reads = collected ? speeds(m_reads) : Speeds(), writes = collected ? speeds(m_writes) : Speeds();
        QHash<DWORD, Disk> disks;
        QList<DriveReading> drives;
        const DWORD present = GetLogicalDrives();
        for (int index = 0; index < 26; ++index) {
            if ((present & 1U << index) == 0)
                continue;
            const QChar letter(u'A' + index);
            const QString root = letter + u":\\"_s;
            const UINT kind = GetDriveTypeW(win::wide(root));
            ULARGE_INTEGER free, total;
            if ((kind != DRIVE_FIXED && kind != DRIVE_REMOVABLE)
                || !GetDiskFreeSpaceExW(win::wide(root), &free, &total, nullptr) || total.QuadPart == 0)
                continue;
            DriveReading drive{.letter = letter,
                               .removable = kind == DRIVE_REMOVABLE,
                               .total = total.QuadPart,
                               .free = free.QuadPart,
                               .read = reads.value(letter),
                               .write = writes.value(letter)};
            wchar_t name[MAX_PATH + 1];
            if (GetVolumeInformationW(win::wide(root), name, DWORD(std::size(name)), nullptr, nullptr, nullptr, nullptr,
                                      0))
                drive.name = QString::fromWCharArray(name);
            if (const auto number = diskNumber(letter)) {
                if (!disks.contains(*number))
                    disks.insert(*number, readDisk(*number));
                const Disk &disk = disks[*number];
                drive.model = disk.model;
                drive.type = disk.type;
                drive.sensors = disk.sensors;
            }
            drives.append(drive);
        }
        return drives;
    }

private:
    using Speeds = QHash<QChar, double>;

    static Speeds speeds(PDH_HCOUNTER counter)
    {
        Speeds speeds;
        for (const auto &[name, value] : win::PdhQuery::values(counter)) {
            if (name.size() == 2 && name[1] == u':')
                speeds.insert(name[0].toUpper(), value);
        }
        return speeds;
    }

    Disk readDisk(DWORD number)
    {
        const Device device = openDevice(u"\\\\.\\PhysicalDrive%1"_s.arg(number));
        if (device == nullptr)
            return {};
        const auto [model, bus] = disk::parseModel(disk::askProperty(device.get(), StorageDeviceProperty));
        LastSensors &last = m_sensors[{number, model}];
        BOOL spinning = TRUE;
        // Don't query a disk in standby, because that would wake it up
        if ((!last.readAt || Clock::now() - *last.readAt >= SENSORS_INTERVAL)
            && (!GetDevicePowerState(device.get(), &spinning) || spinning)) {
            last.sensors = disk::readSensors(device.get(), bus);
            last.readAt = Clock::now();
        }
        return {model, disk::typeName(device.get(), bus), last.sensors};
    }

    struct LastSensors
    {
        std::optional<Clock::time_point> readAt;
        disk::Sensors sensors;
    };

    win::PdhQuery m_query;
    PDH_HCOUNTER m_reads = m_query.add(u"\\LogicalDisk(*)\\Disk Read Bytes/sec"_s);
    PDH_HCOUNTER m_writes = m_query.add(u"\\LogicalDisk(*)\\Disk Write Bytes/sec"_s);
    // The key contains the number and the model, because the number can be reused for another disk
    QHash<std::pair<DWORD, QString>, LastSensors> m_sensors;
};

Poller<QList<DriveReading>> &poller()
{
    static Poller<QList<DriveReading>> poller(
        [] { return [reader = std::make_shared<DiskReader>()] { return reader->read(); }; });
    return poller;
}

QVariantMap toMap(const DriveReading &drive)
{
    const quint64 used = drive.total - drive.free;
    return {
        {u"letter"_s, QString(drive.letter)},
        {u"name"_s, drive.name},
        {u"removable"_s, drive.removable},
        {u"total"_s, drive.total},
        {u"used"_s, used},
        {u"free"_s, drive.free},
        {u"percent"_s, rounded(double(used) / double(drive.total) * 100)},
        {u"read"_s, drive.read},
        {u"write"_s, drive.write},
        {u"model"_s, drive.model},
        {u"type"_s, drive.type},
        {u"temperature"_s, drive.sensors.temperature},
        {u"temperature_limit"_s, drive.sensors.temperatureLimit},
        {u"health"_s, drive.sensors.health},
        {u"written"_s, drive.sensors.written},
        {u"power_on"_s, drive.sensors.powerOn},
    };
}

} // namespace

DiskMonitor::DiskMonitor(QObject *parent)
    : QObject(parent)
    , m_polling(this, poller(), 5000, 1000, [this](const QList<DriveReading> &drives) {
        m_drives.clear();
        for (const DriveReading &drive : drives)
            m_drives.append(toMap(drive));
        emit drivesChanged();
    })
{
}

void DiskMonitor::setUpdateInterval(int interval)
{
    if (m_polling.setInterval(interval))
        emit updateIntervalChanged();
}
