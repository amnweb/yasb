#pragma once

#include "win/handle.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <cfgmgr32.h>

#include <functional>
#include <memory>
#include <optional>

// A HID collection of a receiver or device. All of its reports have the same length.
struct HidCollectionInfo
{
    QString path;
    // True if the device is connected with Bluetooth
    bool bluetooth = false;
    int inputLength = 0;
    int outputLength = 0;

    // An ID that is the same for all collections of a receiver or device
    QString endpoint() const;
};

// Finds all connected Logitech collections
QList<HidCollectionInfo> findHidCollections();

// An open collection. It must only be used by one thread. There is always a pending read.
class HidCollection
{
public:
    // Returns null if it can't be opened
    static std::unique_ptr<HidCollection> open(const HidCollectionInfo &info);
    ~HidCollection();
    Q_DISABLE_COPY_MOVE(HidCollection)

    const HidCollectionInfo &info() const { return m_info; }
    // This event is set when a report is available
    HANDLE ready() const { return m_ready.get(); }
    // Returns the next report, or nothing if the device was disconnected
    std::optional<QByteArray> take();
    // Blocks until the report has been sent
    bool write(const QByteArray &report);

private:
    HidCollection(const HidCollectionInfo &info, HANDLE device);
    bool startReading();

    const HidCollectionInfo m_info;
    const win::Handle m_device;
    const win::Handle m_ready;
    const win::Handle m_written;
    QByteArray m_buffer;
    OVERLAPPED m_reading{};
    // While this is true, Windows writes to m_buffer and m_reading
    bool m_pending = false;
};

// Calls a function on a thread of Windows when an input device is connected
class HidArrivals
{
public:
    explicit HidArrivals(std::function<void()> arrived);
    ~HidArrivals();
    Q_DISABLE_COPY_MOVE(HidArrivals)

private:
    const std::function<void()> m_arrived;
    HCMNOTIFICATION m_notification = nullptr;
};
