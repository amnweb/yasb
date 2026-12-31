#include "services/logitech/hid_collection.h"

#include "services/logitech/hidpp.h"

#include <QDebug>
#include <QRegularExpression>

#include <hidsdi.h>

#include <algorithm>

namespace {

constexpr USHORT LOGITECH = 0x046D;
// The HID++ usage pages: one for receivers and USB devices, one for Bluetooth
constexpr USAGE RECEIVER_PAGE = 0xFF00;
constexpr USAGE BLUETOOTH_PAGE = 0xFF43;
constexpr DWORD WRITE_TIMEOUT = 1000;

GUID hidClass()
{
    GUID guid;
    HidD_GetHidGuid(&guid);
    return guid;
}

std::optional<HidCollectionInfo> describe(const QString &path)
{
    // Open the device without access rights, which is enough to read its attributes
    const win::Handle device(
        CreateFileW(win::wide(path), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
    HIDD_ATTRIBUTES attributes{.Size = sizeof(attributes)};
    PHIDP_PREPARSED_DATA data = nullptr;
    if (device.get() == INVALID_HANDLE_VALUE || !HidD_GetAttributes(device.get(), &attributes)
        || attributes.VendorID != LOGITECH || !HidD_GetPreparsedData(device.get(), &data))
        return std::nullopt;
    HIDP_CAPS caps{};
    const NTSTATUS result = HidP_GetCaps(data, &caps);
    HidD_FreePreparsedData(data);
    if (result != HIDP_STATUS_SUCCESS || (caps.UsagePage != RECEIVER_PAGE && caps.UsagePage != BLUETOOTH_PAGE)
        || (caps.OutputReportByteLength != hidpp::SHORT_LENGTH && caps.OutputReportByteLength != hidpp::LONG_LENGTH))
        return std::nullopt;
    return HidCollectionInfo{path, caps.UsagePage == BLUETOOTH_PAGE, caps.InputReportByteLength,
                             caps.OutputReportByteLength};
}

} // namespace

QString HidCollectionInfo::endpoint() const
{
    // The numbers of the collection and the instance are different for each part of a device
    static const QRegularExpression collection(u"&col[0-9a-f]+"_s);
    static const QRegularExpression instance(u"&[0-9a-f]{4}(#\\{)"_s);
    return path.toLower().remove(collection).replace(instance, u"\\1"_s);
}

QList<HidCollectionInfo> findHidCollections()
{
    GUID guid = hidClass();
    QString paths;
    // Try again if a device was added between the two calls
    CONFIGRET result = CR_BUFFER_SMALL;
    for (int attempt = 0; attempt < 3 && result == CR_BUFFER_SMALL; ++attempt) {
        ULONG size = 0;
        result = CM_Get_Device_Interface_List_SizeW(&size, &guid, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
        if (result != CR_SUCCESS)
            break;
        paths.resize(size);
        result = CM_Get_Device_Interface_ListW(&guid, nullptr, reinterpret_cast<wchar_t *>(paths.data()), size,
                                               CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
    }
    if (result != CR_SUCCESS) {
        qWarning() << "Could not list the input devices: CONFIGRET" << result;
        return {};
    }
    QList<HidCollectionInfo> collections;
    for (const QString &path : paths.split(QChar(u'\0'), Qt::SkipEmptyParts)) {
        // Written as vid_046d, or as 046d_pid for Bluetooth
        if (!path.contains(u"046d"_s, Qt::CaseInsensitive))
            continue;
        if (const auto collection = describe(path))
            collections.append(*collection);
    }
    return collections;
}

std::unique_ptr<HidCollection> HidCollection::open(const HidCollectionInfo &info)
{
    const HANDLE device = CreateFileW(win::wide(info.path), GENERIC_READ | GENERIC_WRITE,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED,
                                      nullptr);
    if (device == INVALID_HANDLE_VALUE)
        return nullptr;
    std::unique_ptr<HidCollection> collection(new HidCollection(info, device));
    return collection->startReading() ? std::move(collection) : nullptr;
}

HidCollection::HidCollection(const HidCollectionInfo &info, HANDLE device)
    : m_info(info)
    , m_device(device)
    , m_ready(CreateEventW(nullptr, TRUE, FALSE, nullptr))
    , m_written(CreateEventW(nullptr, TRUE, FALSE, nullptr))
    , m_buffer(std::max(info.inputLength, hidpp::LONG_LENGTH), '\0')
{
}

HidCollection::~HidCollection()
{
    if (m_pending) {
        CancelIoEx(m_device.get(), &m_reading);
        DWORD size = 0;
        GetOverlappedResult(m_device.get(), &m_reading, &size, TRUE);
    }
}

bool HidCollection::startReading()
{
    m_reading = {.hEvent = m_ready.get()};
    // If ReadFile fails immediately, the event is never set
    m_pending = ReadFile(m_device.get(), m_buffer.data(), DWORD(m_buffer.size()), nullptr, &m_reading)
                || GetLastError() == ERROR_IO_PENDING;
    return m_pending;
}

std::optional<QByteArray> HidCollection::take()
{
    DWORD size = 0;
    const bool read = GetOverlappedResult(m_device.get(), &m_reading, &size, FALSE);
    if (!read && GetLastError() == ERROR_IO_INCOMPLETE)
        return QByteArray();
    m_pending = false;
    ResetEvent(m_ready.get());
    if (!read)
        return std::nullopt;
    // Copy the data, because the next read reuses the buffer
    const QByteArray report(m_buffer.constData(), size);
    return startReading() ? std::optional(report) : std::nullopt;
}

bool HidCollection::write(const QByteArray &report)
{
    // Windows only accepts reports with exactly this length
    const QByteArray data = report.leftJustified(m_info.outputLength, '\0', true);
    OVERLAPPED writing{.hEvent = m_written.get()};
    if (!WriteFile(m_device.get(), data.constData(), DWORD(data.size()), nullptr, &writing)
        && GetLastError() != ERROR_IO_PENDING)
        return false;
    if (WaitForSingleObject(m_written.get(), WRITE_TIMEOUT) != WAIT_OBJECT_0)
        CancelIoEx(m_device.get(), &writing);
    DWORD size = 0;
    return GetOverlappedResult(m_device.get(), &writing, &size, TRUE);
}

HidArrivals::HidArrivals(std::function<void()> arrived)
    : m_arrived(std::move(arrived))
{
    CM_NOTIFY_FILTER filter{.cbSize = sizeof(filter), .FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE};
    filter.u.DeviceInterface.ClassGuid = hidClass();
    const auto callback = [](HCMNOTIFICATION, PVOID context, CM_NOTIFY_ACTION action, PCM_NOTIFY_EVENT_DATA,
                             DWORD) -> DWORD {
        if (action == CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL)
            static_cast<HidArrivals *>(context)->m_arrived();
        return ERROR_SUCCESS;
    };
    if (const CONFIGRET result = CM_Register_Notification(&filter, this, callback, &m_notification);
        result != CR_SUCCESS) {
        m_notification = nullptr;
        qWarning() << "Could not watch for new input devices: CONFIGRET" << result;
    }
}

HidArrivals::~HidArrivals()
{
    // This waits for a callback that is still running
    if (m_notification != nullptr)
        CM_Unregister_Notification(m_notification);
}
