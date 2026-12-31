#include "core/log.h"

#include "core/settings.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QRegularExpression>
#include <QThread>

#include <csignal>

#include <io.h>
#include <windows.h>

namespace logging {

namespace {

constexpr qint64 MAX_SIZE = 1024 * 1024;
constexpr int OLD_FILES = 5;

struct Level
{
    const char *name;
    const char *color;
};

Level levelOf(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:
        return {"DEBUG", "\033[94m"};
    case QtInfoMsg:
        return {"INFO", "\033[92m"};
    case QtWarningMsg:
        return {"WARNING", "\033[93m"};
    case QtCriticalMsg:
        return {"ERROR", "\033[91m"};
    case QtFatalMsg:
        break;
    }
    return {"CRITICAL", "\033[41m"};
}

struct State
{
    QMutex mutex;
    QFile file;
    // The same file for a crash, which can't use QFile because it allocates memory
    HANDLE crashFile = INVALID_HANDLE_VALUE;
    bool alsoToConsole = true;
    std::function<void(const QString &)> listener;
};

State &state()
{
    // Never deleted, because threads can write to the log until the process ends
    static State *const instance = new State;
    return *instance;
}

bool openFile(State &log)
{
    const bool opened = log.file.open(QIODevice::WriteOnly | QIODevice::Append);
    log.crashFile = opened ? HANDLE(_get_osfhandle(log.file.handle())) : INVALID_HANDLE_VALUE;
    return opened;
}

void rotate(State &log)
{
    const QString name = log.file.fileName();
    log.crashFile = INVALID_HANDLE_VALUE;
    log.file.close();
    QFile::remove(name + u".%1"_s.arg(OLD_FILES));
    for (int number = OLD_FILES - 1; number > 0; --number)
        QFile::rename(name + u".%1"_s.arg(number), name + u".%1"_s.arg(number + 1));
    QFile::rename(name, name + u".1"_s);
    // If the file can't be opened again, logging to it stops. The console still shows all messages.
    std::ignore = openFile(log);
}

bool isNoise(const QString &message)
{
    static constexpr QLatin1StringView prefixes[] = {
        "QObject::disconnect"_L1,
        "Could not create pixmap from"_L1,
        "Retrying to obtain clipboard"_L1,
        "QEventDispatcherWin32Private::registerTimer: Failed to create a precise timer"_L1,
        // Only in debug builds of Qt, which don't expect a window in the space that the bar reserves
        "QSGThreadedRenderLoop: expose event received for window"_L1,
    };
    return std::ranges::any_of(prefixes, [&](QLatin1StringView prefix) { return message.startsWith(prefix); });
}

QString threadName()
{
    const QThread *thread = QThread::currentThread();
    if (thread == nullptr || thread->isMainThread())
        return u"Main"_s;
    return thread->objectName().isEmpty() ? u"Worker"_s : thread->objectName();
}

void handle(QtMsgType type, const QMessageLogContext &context, const QString &text)
{
    if (text.isEmpty() || isNoise(text))
        return;
    // Hot reload adds a revision to the URL of QML files, so remove it here
    static const QRegularExpression revision(u"\\?revision=\\d+"_s);
    const QString message = QString(text).remove(revision);
    const QDateTime now = QDateTime::currentDateTime();
    const Level level = levelOf(type);

    const QString file = QFileInfo(QString::fromUtf8(context.file)).fileName();
    // Messages from Qt itself have a category instead of a file name
    const QString source = file.isEmpty() ? QString::fromUtf8(context.category)
                                          : u"%1:%2"_s.arg(file).arg(context.line);
    const QString line = u"%1 [%2] [%3] [%4]: %5\n"_s.arg(now.toString(u"yyyy-MM-dd HH:mm:ss.zzz"_s),
                                                          QLatin1StringView(level.name), threadName(), source, message);
    const QString colored = u"%1 %2%3\033[0m: %4"_s.arg(now.toString(u"HH:mm:ss.zzz"_s), QLatin1StringView(level.color),
                                                        QString::fromLatin1(level.name).rightJustified(8), message);

    State &log = state();
    const QMutexLocker lock(&log.mutex);
    if (log.file.isOpen()) {
        log.file.write(line.toUtf8());
        log.file.flush();
        if (log.file.size() > MAX_SIZE)
            rotate(log);
    }
    if (const HANDLE console = GetStdHandle(STD_ERROR_HANDLE);
        log.alsoToConsole && console && console != INVALID_HANDLE_VALUE) {
        const QByteArray bytes = colored.toUtf8() + '\n';
        DWORD written = 0;
        WriteFile(console, bytes.constData(), DWORD(bytes.size()), &written, nullptr);
    }
    if (log.listener)
        log.listener(colored);
}

// Writes the reason and the module and offset of every stack frame to yasb.log when YASB crashes. The heap can be
// damaged, so nothing here may allocate memory, as the ANSI versions of Windows' functions do. YASB could hang then.
void writeCrash(const char *reason)
{
    char text[4096];
    int length = snprintf(text, sizeof text, "YASB crashed: %s\n", reason);
    // A character can take 3 bytes in UTF-8
    char name[3 * MAX_PATH] = "?";
    void *frames[48];
    const USHORT count = CaptureStackBackTrace(0, ARRAYSIZE(frames), frames, nullptr);
    for (USHORT index = 0; index < count && length < int(sizeof text - sizeof name) - 64; ++index) {
        HMODULE module = nullptr;
        wchar_t path[MAX_PATH] = L"?";
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               static_cast<const wchar_t *>(frames[index]), &module))
            GetModuleFileNameW(module, path, ARRAYSIZE(path));
        const wchar_t *separator = wcsrchr(path, L'\\');
        WideCharToMultiByte(CP_UTF8, 0, separator ? separator + 1 : path, -1, name, sizeof name, nullptr, nullptr);
        length += snprintf(
            text + length, sizeof text - length, "  %s+%#llx\n", name,
            static_cast<unsigned long long>(static_cast<char *>(frames[index]) - reinterpret_cast<char *>(module)));
    }
    // Don't lock the mutex, because the crashed thread may own it
    DWORD written = 0;
    WriteFile(state().crashFile, text, DWORD(length), &written, nullptr);
}

LONG WINAPI logException(EXCEPTION_POINTERS *exception)
{
    char reason[64];
    snprintf(reason, sizeof reason, "exception %#010lx at %p", exception->ExceptionRecord->ExceptionCode,
             exception->ExceptionRecord->ExceptionAddress);
    writeCrash(reason);
    return EXCEPTION_CONTINUE_SEARCH;
}

// Windows ends a program with a damaged heap without calling its exception filter, but it does call vectored handlers
LONG WINAPI logDamagedHeap(EXCEPTION_POINTERS *exception)
{
    constexpr DWORD HEAP_CORRUPTION = 0xC0000374;
    return exception->ExceptionRecord->ExceptionCode == HEAP_CORRUPTION ? logException(exception)
                                                                        : EXCEPTION_CONTINUE_SEARCH;
}

void logAbort(int)
{
    writeCrash("abort");
}

} // namespace

void start(const QString &file, const QString &app, bool alsoToConsole)
{
    State &log = state();
    log.alsoToConsole = alsoToConsole;
    QDir().mkpath(QFileInfo(file).path());
    log.file.setFileName(file);
    if (!openFile(log))
        fprintf(stderr, "Could not open the log %s\n", qPrintable(file));
    SetUnhandledExceptionFilter(logException);
    AddVectoredExceptionHandler(FALSE, logDamagedHeap);
    std::signal(SIGABRT, logAbort);
    qInstallMessageHandler(handle);
    qInfo().noquote() << app << u"v%1"_s.arg(QLatin1StringView(settings::VERSION));
}

void setListener(std::function<void(const QString &)> listener)
{
    State &log = state();
    const QMutexLocker lock(&log.mutex);
    log.listener = std::move(listener);
}

} // namespace logging
