#include "services/systray/tray_hook.h"

#include "core/paths.h"
#include "win/system/pipe_server.h"
#include "win/system/process.h"
#include "win/window/desktop.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <tlhelp32.h>

#include <cstring>

namespace {

// The DLL unloads itself from Explorer when this mutex is released
constexpr wchar_t ALIVE[] = L"Global\\YASBTrayHookAlive";
const QString PIPE = uR"(\\.\pipe\yasb_systray_monitor)"_s;
constexpr DWORD BUFFER_SIZE = 32 * 1024;
constexpr DWORD CONNECT_TIMEOUT = 3000;

#if defined(_M_ARM64)
const QString DLL = u"YASBTrayHook_arm64.dll"_s;
constexpr USHORT MACHINE = IMAGE_FILE_MACHINE_ARM64;
#else
const QString DLL = u"YASBTrayHook.dll"_s;
constexpr USHORT MACHINE = IMAGE_FILE_MACHINE_AMD64;
#endif

#pragma pack(push, 1)
// The header sent by the DLL. It is followed by the text or the data of the taskbar message, and by the pixels of the
// icon.
struct Header
{
    enum Type : DWORD { Text = 1, Message = 2 };

    DWORD type;
    DWORDLONG kind;
    DWORD dataSize;
    DWORD iconWidth;
    DWORD iconHeight;
    DWORD iconSize;
};
#pragma pack(pop)

QString dllPath()
{
    return QDir::toNativeSeparators(paths::librariesDir() + u'/' + DLL);
}

// Explorer keeps the file open while YASB is running, so it gets a copy. Otherwise the installer would ask the user to
// close Explorer. It is only copied if it is new. Returns an empty string if the file can't be copied.
QString copyOfDll()
{
    const QString copy = paths::appData(u"services/systray/"_s + DLL);
    const QFileInfo installed(dllPath()), copied(copy);
    // Windows gives a copy the date of the original
    if (copied.size() == installed.size() && copied.lastModified() == installed.lastModified())
        return QDir::toNativeSeparators(copy);
    QFile::remove(copy);
    QFile dll(dllPath());
    if (dll.copy(copy))
        return QDir::toNativeSeparators(copy);
    qCritical().noquote() << "Could not copy" << dllPath() << "to" << copy << "-" << dll.errorString();
    return {};
}

// Returns 0 if Explorer isn't running, for example during a restart, or if another program is used as the shell
DWORD explorerProcess()
{
    const DWORD process = win::windowProcess(GetShellWindow());
    wchar_t folder[MAX_PATH];
    if (process == 0 || GetSystemWindowsDirectoryW(folder, UINT(std::size(folder))) == 0)
        return 0;
    const QString expected = QString::fromWCharArray(folder) + u"\\explorer.exe"_s;
    return win::processPath(process).compare(expected, Qt::CaseInsensitive) == 0 ? process : 0;
}

bool isLoadedIn(DWORD process)
{
    // Get all names with one snapshot. GetModuleBaseName would read the whole module list of Explorer for each of its
    // hundreds of DLLs.
    HANDLE taken = INVALID_HANDLE_VALUE;
    do {
        taken = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, process);
        // If Explorer has loaded a DLL in the meantime, this fails with ERROR_BAD_LENGTH and has to be repeated
    } while (taken == INVALID_HANDLE_VALUE && GetLastError() == ERROR_BAD_LENGTH);
    if (taken == INVALID_HANDLE_VALUE)
        return false;
    const win::Handle snapshot(taken);
    MODULEENTRY32W module{.dwSize = sizeof module};
    for (BOOL found = Module32FirstW(taken, &module); found; found = Module32NextW(taken, &module)) {
        if (DLL.compare(QStringView(module.szModule), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

} // namespace

TrayHook::TrayHook()
    : m_stop(CreateEventW(nullptr, TRUE, FALSE, nullptr))
{
}

TrayHook::~TrayHook()
{
    CloseHandle(m_stop);
}

void TrayHook::stop()
{
    SetEvent(m_stop);
}

bool TrayHook::isSupported()
{
    USHORT process = 0, native = 0;
    // The DLL can only be loaded into Explorer if it was built for the architecture of Windows
    if (!IsWow64Process2(GetCurrentProcess(), &process, &native) || native != MACHINE) {
        qInfo() << "The tray hook does not run on this processor, so YASB takes the place of the tray";
        return false;
    }
    if (!QFileInfo::exists(dllPath())) {
        qWarning().noquote() << dllPath() << "is missing, so YASB takes the place of the tray";
        return false;
    }
    return true;
}

bool TrayHook::wait(DWORD milliseconds) const
{
    return WaitForSingleObject(m_stop, milliseconds) == WAIT_TIMEOUT;
}

void TrayHook::run()
{
    // Only one YASB can use the hook. After a restart, wait until the old DLL has been unloaded from Explorer.
    const win::Handle alive(CreateMutexW(nullptr, FALSE, ALIVE));
    const HANDLE handles[]{m_stop, alive.get()};
    if (alive == nullptr) {
        qCritical().noquote() << "Could not create the mutex of the tray hook:" << win::errorText();
        return;
    }
    const DWORD owned = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
    if (owned != WAIT_OBJECT_0 + 1 && owned != WAIT_ABANDONED_0 + 1)
        return;
    {
        win::PipeServer pipe(PIPE, BUFFER_SIZE, m_stop);
        if (!pipe.isValid())
            qCritical().noquote() << "Could not create the pipe of the tray hook:" << win::errorText();
        // Repeated after a restart of Explorer
        while (pipe.isValid() && wait(0)) {
            const DWORD explorer = explorerProcess();
            if (explorer == 0) {
                wait(1000);
                continue;
            }
            HHOOK hook = nullptr;
            if (!isLoadedIn(explorer)) {
                hook = inject(explorer);
                if (hook == nullptr) {
                    wait(5000);
                    continue;
                }
            }
            const bool connected = pipe.connect(CONNECT_TIMEOUT);
            if (hook != nullptr)
                UnhookWindowsHookEx(hook);
            if (connected) {
                emit ready();
                while (const auto message = pipe.read())
                    handle(*message);
            }
            pipe.disconnect();
            wait(connected ? 3000 : 1000);
        }
    }
    ReleaseMutex(alive.get());
}

HHOOK TrayHook::inject(DWORD explorer) const
{
    qInfo() << "Loading the tray hook into Explorer, process" << explorer;
    const QString path = copyOfDll();
    if (path.isEmpty())
        return nullptr;
    const HMODULE dll = LoadLibraryW(win::wide(path));
    const FARPROC procedure = dll != nullptr ? GetProcAddress(dll, "GetMsgProc") : nullptr;
    HHOOK hook = nullptr;
    if (procedure == nullptr) {
        qCritical().noquote() << "Could not load" << path << "-" << win::errorText();
    } else {
        // Explorer creates the taskbar a moment after it was started
        HWND tray = nullptr;
        for (int tries = 0; tray == nullptr && tries < 60 && (tries == 0 || wait(50)); ++tries) {
            for (HWND window = nullptr; (window = FindWindowExW(nullptr, window, L"Shell_TrayWnd", nullptr));) {
                if (win::windowProcess(window) == explorer)
                    tray = window;
            }
        }
        const DWORD thread = tray != nullptr ? GetWindowThreadProcessId(tray, nullptr) : 0;
        if (thread != 0)
            hook = SetWindowsHookExW(WH_GETMESSAGE, reinterpret_cast<HOOKPROC>(reinterpret_cast<void *>(procedure)),
                                     dll, thread);
        if (hook != nullptr)
            // Explorer loads the DLL when it processes its next message
            PostThreadMessageW(thread, WM_NULL, 0, 0);
        else if (wait(0))
            qCritical().noquote() << "Could not hook Explorer's taskbar:" << win::errorText();
    }
    if (dll != nullptr)
        FreeLibrary(dll);
    return hook;
}

void TrayHook::handle(const QByteArray &message)
{
    Header header{};
    if (message.size() < qsizetype(sizeof header.type))
        return;
    std::memcpy(&header, message.data(), size_t(std::min<qsizetype>(message.size(), sizeof header)));
    if (header.type == Header::Text) {
        qInfo().noquote() << QString::fromUtf8(message.sliced(sizeof header.type)).trimmed();
        return;
    }
    const qsizetype pixelsStart = qsizetype(sizeof header) + header.dataSize;
    if (header.type != Header::Message || message.size() < pixelsStart + header.iconSize)
        return;
    QImage image;
    if (header.iconSize > 0 && header.iconSize == quint64(header.iconWidth) * header.iconHeight * 4)
        // Copy the pixels, because the message is destroyed afterwards
        image = QImage(reinterpret_cast<const uchar *>(message.data()) + pixelsStart, int(header.iconWidth),
                       int(header.iconHeight), int(header.iconWidth) * 4, QImage::Format_RGBA8888)
                    .copy();
    if (const auto read = TrayMessage::read(QByteArrayView(message).sliced(sizeof header, header.dataSize), image))
        emit received(*read);
}
