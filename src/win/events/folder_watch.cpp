#include "win/events/folder_watch.h"

#include "win/windows.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QWinEventNotifier>

#include <array>

namespace {

// 64 KB is the maximum for folders on a network drive
constexpr DWORD BUFFER_SIZE = 64 * 1024;
constexpr DWORD CHANGES = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE;

} // namespace

struct win::FolderWatch::Native
{
    HANDLE directory = INVALID_HANDLE_VALUE;
    OVERLAPPED overlapped{};
    // Windows writes to the buffer while a read is pending. It must be aligned to a DWORD.
    alignas(DWORD) std::array<std::byte, BUFFER_SIZE> buffer;
    bool pending = false;
    QWinEventNotifier notifier;
};

std::unique_ptr<win::FolderWatch> win::FolderWatch::create(const QString &folder, bool recursive,
                                                           std::function<void(const QString &)> changed)
{
    std::unique_ptr<FolderWatch> watch(new FolderWatch(folder, recursive, std::move(changed)));
    Native &native = *watch->m_native;
    native.directory = CreateFileW(win::wide(QDir::toNativeSeparators(folder)), FILE_LIST_DIRECTORY,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                   FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    native.overlapped.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (native.directory == INVALID_HANDLE_VALUE || !watch->listen()) {
        qWarning().noquote() << u"Could not watch %1 for changes: %2"_s.arg(folder, win::errorText());
        return nullptr;
    }
    native.notifier.setHandle(native.overlapped.hEvent);
    QObject::connect(&native.notifier, &QWinEventNotifier::activated, &native.notifier,
                     [self = watch.get()] { self->read(); });
    native.notifier.setEnabled(true);
    return watch;
}

win::FolderWatch::FolderWatch(const QString &folder, bool recursive, std::function<void(const QString &)> changed)
    : m_folder(folder)
    , m_recursive(recursive)
    , m_changed(std::move(changed))
    , m_native(std::make_unique<Native>())
{
}

win::FolderWatch::~FolderWatch()
{
    close();
    if (m_native->overlapped.hEvent != nullptr)
        CloseHandle(m_native->overlapped.hEvent);
}

void win::FolderWatch::close()
{
    Native &native = *m_native;
    native.notifier.setEnabled(false);
    if (std::exchange(native.pending, false)) {
        CancelIoEx(native.directory, &native.overlapped);
        // Wait until the read has been cancelled, because Windows can still write to the buffer
        DWORD size = 0;
        GetOverlappedResult(native.directory, &native.overlapped, &size, TRUE);
    }
    if (native.directory != INVALID_HANDLE_VALUE)
        CloseHandle(std::exchange(native.directory, INVALID_HANDLE_VALUE));
}

bool win::FolderWatch::listen()
{
    Native &native = *m_native;
    ResetEvent(native.overlapped.hEvent);
    native.pending = ReadDirectoryChangesW(native.directory, native.buffer.data(), BUFFER_SIZE, m_recursive, CHANGES,
                                           nullptr, &native.overlapped, nullptr);
    return native.pending;
}

void win::FolderWatch::read()
{
    Native &native = *m_native;
    DWORD size = 0;
    const DWORD error = GetOverlappedResult(native.directory, &native.overlapped, &size, FALSE) ? ERROR_SUCCESS
                                                                                                : GetLastError();
    native.pending = false;
    QStringList paths;
    if (error == ERROR_SUCCESS && size > 0) {
        for (const std::byte *entry = native.buffer.data();;) {
            const auto *change = reinterpret_cast<const FILE_NOTIFY_INFORMATION *>(entry);
            const QString name = QString::fromWCharArray(change->FileName,
                                                         qsizetype(change->FileNameLength / sizeof(wchar_t)));
            const QString path = m_folder + u'/' + QDir::fromNativeSeparators(name);
            // A folder is reported as modified whenever a file in it changes, but the file has its own notification
            if (change->Action != FILE_ACTION_MODIFIED || !QFileInfo(path).isDir())
                paths.append(path);
            if (change->NextEntryOffset == 0)
                break;
            entry += change->NextEntryOffset;
        }
    } else if (error == ERROR_SUCCESS || error == ERROR_NOTIFY_ENUM_DIR) {
        // There were too many changes for the buffer, so report the whole folder
        paths.append(m_folder);
    }
    if ((error != ERROR_SUCCESS && error != ERROR_NOTIFY_ENUM_DIR) || !listen()) {
        qWarning().noquote() << u"Stopped watching %1 for changes: %2"_s.arg(
            m_folder, win::errorText(error != ERROR_SUCCESS ? error : GetLastError()));
        close();
    }
    // Call this last, because the handler can delete this object
    const auto changed = m_changed;
    for (const QString &path : std::as_const(paths))
        changed(path);
}
