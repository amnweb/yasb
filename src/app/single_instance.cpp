#include "app/single_instance.h"

#include "win/windows.h"

#include <QDeadlineTimer>
#include <QDebug>
#include <QThread>

using namespace std::chrono_literals;

bool acquireSingleInstance(const char *lock, bool wait)
{
    const QDeadlineTimer deadline(wait ? 10s : 0s);
    for (bool waiting = false;; waiting = true) {
        const HANDLE mutex = CreateMutexA(nullptr, FALSE, lock);
        const DWORD error = GetLastError();
        if (mutex != nullptr && error != ERROR_ALREADY_EXISTS) {
            if (waiting)
                qInfo() << "Previous instance exited, continuing startup.";
            return true;
        }
        if (mutex == nullptr) {
            qCritical().noquote() << "Failed to create the single instance mutex:" << win::errorText(error);
            return false;
        }
        CloseHandle(mutex);
        if (deadline.hasExpired()) {
            qCritical() << (waiting ? "Timeout waiting for previous instance. Aborting start."
                                    : "Another instance of YASB is already running.");
            return false;
        }
        if (!waiting)
            qInfo() << "Waiting for previous YASB instance to exit...";
        QThread::sleep(100ms);
    }
}
