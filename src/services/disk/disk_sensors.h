#pragma once

#include "win/windows.h"

#include <QByteArray>
#include <QHash>
#include <QString>

#include <utility>

// Reads the sensors of a disk. The parsers get the raw response of the device, which is empty if there was none.
namespace disk {

inline constexpr int UNKNOWN = -1;

struct Sensors
{
    // In °C
    int temperature = UNKNOWN;
    int temperatureLimit = UNKNOWN;
    // In percent
    int health = UNKNOWN;
    // In bytes
    qint64 written = UNKNOWN;
    // In hours
    qint64 powerOn = UNKNOWN;
};

// The 6 raw bytes of every SMART attribute, by its ID
using Smart = QHash<quint8, quint64>;

// Returns the model and the bus type
std::pair<QString, int> parseModel(const QByteArray &descriptor);
// Returns the temperature and the warning limit
std::pair<int, int> parseTemperature(const QByteArray &descriptor);

int parseNvmeHealth(const QByteArray &log);
qint64 parseNvmeWritten(const QByteArray &log);
qint64 parseNvmePowerOn(const QByteArray &log);

Smart parseSmart(const QByteArray &table);
int parseSmartTemperature(const Smart &smart);
int parseAtaHealth(const QByteArray &page);
qint64 parseAtaPowerOn(const QByteArray &page);
// Returns the total bytes written from SMART. The unit is the one that matches the statistics log.
qint64 parseAtaWritten(const Smart &smart, const QByteArray &page);

// Returns the response of a DeviceIoControl call. Empty if the device doesn't support it.
QByteArray ask(HANDLE device, DWORD code, const QByteArray &question, DWORD size);
QByteArray askProperty(HANDLE device, int property);
// NVMe, SSD, HDD, USB or SD. Empty if it is unknown.
QString typeName(HANDLE device, int bus);
Sensors readSensors(HANDLE device, int bus);

} // namespace disk
