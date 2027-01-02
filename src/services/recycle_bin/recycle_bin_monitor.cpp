#include "services/recycle_bin/recycle_bin_monitor.h"

#include "core/background.h"

#include <QCoreApplication>
#include <QDebug>

#include <shellapi.h>

// Set to stop the watching thread
struct RecycleBinMonitor::StopEvent
{
    HANDLE handle = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    StopEvent() = default;
    ~StopEvent() { CloseHandle(handle); }
    Q_DISABLE_COPY_MOVE(StopEvent)
};

RecycleBinMonitor &RecycleBinMonitor::instance()
{
    static auto *monitor = new RecycleBinMonitor(qApp);
    return *monitor;
}

RecycleBinMonitor::RecycleBinMonitor(QObject *parent)
    : QObject(parent)
{
    // Deleting many files causes many changes
    m_cooldown.setSingleShot(true);
    m_cooldown.setInterval(500);
    connect(&m_cooldown, &QTimer::timeout, this, &RecycleBinMonitor::readIfStale);
}

void RecycleBinMonitor::join(QObject *user)
{
    connect(user, &QObject::destroyed, this, [this] {
        if (--m_users == 0) {
            SetEvent(m_stop->handle);
            m_stop.reset();
        }
    });
    if (m_users++ > 0)
        return;
    const auto stop = m_stop = std::make_shared<StopEvent>();
    background::start([this, stop] {
        watch(*stop, [this, stop] {
            background::post([this, stop] {
                if (m_stop == stop)
                    touched();
            });
        });
    });
}

// Calls changed when all fixed drives are being watched, and after every change. Runs until stop is set.
void RecycleBinMonitor::watch(const StopEvent &stop, const std::function<void()> &changed)
{
    // The stop event is the first handle, so it is preferred if a drive is signaled at the same time
    QList<HANDLE> handles{stop.handle};
    const DWORD drives = GetLogicalDrives();
    for (int index = 0; index < 26; ++index) {
        const QString root = QChar(u'A' + index) + u":\\"_s;
        if ((drives & 1U << index) == 0 || GetDriveTypeW(win::wide(root)) != DRIVE_FIXED)
            continue;
        const HANDLE change = FindFirstChangeNotificationW(win::wide(root + u"$Recycle.Bin"_s), TRUE,
                                                           FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_FILE_NAME);
        if (change != INVALID_HANDLE_VALUE)
            handles.append(change);
    }
    changed();
    while (handles.size() > 1) {
        const DWORD result = WaitForMultipleObjects(DWORD(handles.size()), handles.constData(), FALSE, INFINITE);
        const qsizetype index = result - WAIT_OBJECT_0;
        if (index <= 0 || index >= handles.size()) {
            if (index != 0)
                qWarning().noquote() << "Could not wait for Recycle Bin changes:" << win::errorText();
            break;
        }
        changed();
        if (!FindNextChangeNotification(handles[index])) {
            qWarning().noquote() << "Could not watch a Recycle Bin any longer:" << win::errorText();
            FindCloseChangeNotification(handles.takeAt(index));
        }
    }
    for (const HANDLE handle : handles.sliced(1))
        FindCloseChangeNotification(handle);
}

void RecycleBinMonitor::touched()
{
    m_stale = true;
    readIfStale();
}

void RecycleBinMonitor::readIfStale()
{
    if (!m_stale || m_reading || m_cooldown.isActive())
        return;
    m_stale = false;
    m_reading = true;
    m_cooldown.start();
    background::run(
        this,
        [] {
            SHQUERYRBINFO info{.cbSize = sizeof info};
            const HRESULT result = SHQueryRecycleBinW(nullptr, &info);
            if (FAILED(result))
                throw std::runtime_error(win::errorText(DWORD(result)).toStdString());
            return Contents{qulonglong(info.i64NumItems), qulonglong(info.i64Size)};
        },
        [this](const Contents &contents, const QString &error) {
            m_reading = false;
            if (error.isEmpty() && contents != m_contents) {
                m_contents = contents;
                emit changed();
            }
            readIfStale();
        },
        u"Could not read the Recycle Bin"_s);
}

void RecycleBinMonitor::empty()
{
    static bool emptying = false;
    if (std::exchange(emptying, true))
        return;
    background::run(
        qApp,
        [] {
            // Whether cancelling returns an error depends on the version of Windows
            const HRESULT result = SHEmptyRecycleBinW(nullptr, nullptr, SHERB_NOSOUND);
            if (FAILED(result) && result != HRESULT_FROM_WIN32(ERROR_CANCELLED))
                qWarning().noquote() << "Could not empty the Recycle Bin:" << win::errorText(DWORD(result));
            return true;
        },
        [](bool, const QString &) { emptying = false; }, u"Could not empty the Recycle Bin"_s,
        COINIT_APARTMENTTHREADED);
}
