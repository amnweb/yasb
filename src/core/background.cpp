#include "core/background.h"

#include "win/text.h"

#include <QCoreApplication>
#include <QDebug>
#include <QScopeGuard>
#include <QThread>

#include <winrt/base.h>

#include <condition_variable>
#include <mutex>
#include <queue>
#include <thread>

namespace {

std::mutex exitMutex;
bool exiting = false;

} // namespace

void background::start(std::function<void()> work, DWORD apartment)
{
    std::thread([work = std::move(work), apartment]() mutable {
        const HRESULT com = CoInitializeEx(nullptr, apartment | COINIT_DISABLE_OLE1DDE);
        try {
            work();
        } catch (...) {
            caught(u"Work in the background failed"_s);
        }
        // Release this before COM shuts down, because it may hold COM objects
        work = nullptr;
        if (SUCCEEDED(com))
            CoUninitialize();
    }).detach();
}

QThread *background::startEventThread(const QString &name)
{
    auto *thread = new QThread;
    thread->setObjectName(name);
    // COM is initialized per thread, so this has to run on the new one
    QObject::connect(thread, &QThread::started,
                     [] { CoInitializeEx(nullptr, COINIT_MULTITHREADED | COINIT_DISABLE_OLE1DDE); });
    thread->start();
    return thread;
}

struct background::Tasks::Running
{
    std::mutex mutex;
    std::condition_variable ended;
    int count = 0;
};

background::Tasks::Tasks()
    : m_running(std::make_shared<Running>())
{
}

background::Tasks::~Tasks()
{
    wait();
}

void background::Tasks::start(std::function<void()> work)
{
    {
        const std::lock_guard lock(m_running->mutex);
        ++m_running->count;
    }
    background::start([running = m_running, work = std::move(work)]() mutable {
        const auto end = qScopeGuard([&] {
            work = nullptr;
            const std::lock_guard lock(running->mutex);
            --running->count;
            running->ended.notify_all();
        });
        work();
    });
}

void background::Tasks::wait()
{
    std::unique_lock lock(m_running->mutex);
    m_running->ended.wait(lock, [this] { return m_running->count == 0; });
}

void background::post(std::function<void()> work)
{
    // Work can finish while the application is shutting down. Qt calls this routine before the application object is
    // destroyed.
    static const bool registered = [] {
        qAddPostRoutine([] {
            const std::lock_guard lock(exitMutex);
            exiting = true;
        });
        return true;
    }();
    Q_UNUSED(registered)
    const std::lock_guard lock(exitMutex);
    if (!exiting && qApp != nullptr)
        QMetaObject::invokeMethod(qApp, std::move(work), Qt::QueuedConnection);
}

QString background::caught(const QString &failure)
{
    try {
        throw;
    } catch (const Failure &error) {
        return error.text;
    } catch (const winrt::hresult_error &error) {
        qWarning().noquote() << failure << "-" << win::text(error.message()).trimmed()
                             << u"(0x%1)"_s.arg(quint32(error.code().value), 8, 16, u'0');
    } catch (const std::exception &error) {
        qWarning().noquote() << failure << "-" << QString::fromLocal8Bit(error.what());
    } catch (...) {
        qWarning().noquote() << failure;
    }
    return failure;
}

struct background::Worker::Queue
{
    std::mutex mutex;
    std::condition_variable changed;
    std::queue<std::function<void()>> work;
    bool started = false;
    bool ending = false;

    void run()
    {
        std::unique_lock lock(mutex);
        while (true) {
            changed.wait(lock, [this] { return ending || !work.empty(); });
            if (work.empty())
                return;
            std::function<void()> next = std::move(work.front());
            work.pop();
            lock.unlock();
            try {
                next();
            } catch (...) {
                caught(u"Work in the background failed"_s);
            }
            // Destroy the work on this thread, because it can own objects that must not be released elsewhere
            next = nullptr;
            lock.lock();
        }
    }
};

background::Worker::Worker()
    : m_queue(std::make_shared<Queue>())
{
}

background::Worker::~Worker()
{
    {
        const std::lock_guard lock(m_queue->mutex);
        m_queue->ending = true;
    }
    m_queue->changed.notify_one();
}

void background::Worker::submit(std::function<void()> work)
{
    bool starts = false;
    {
        const std::lock_guard lock(m_queue->mutex);
        m_queue->work.push(std::move(work));
        starts = !std::exchange(m_queue->started, true);
    }
    if (starts)
        start([queue = m_queue] { queue->run(); });
    else
        m_queue->changed.notify_one();
}
