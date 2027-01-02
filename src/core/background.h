#pragma once

#include "win/windows.h"

#include <QObject>
#include <QPointer>
#include <QString>

#include <objbase.h>

#include <functional>
#include <future>
#include <memory>
#include <type_traits>

class QThread;

// Runs slow work, such as waiting for a Windows service, away from the GUI thread
namespace background {

// Thrown by work with a message for the user
struct Failure
{
    QString text;
};

// Thrown by work after a stop was requested. This is not reported as an error.
struct Cancelled
{
};

// Runs work on a new thread with COM initialized. YASB doesn't wait for it when it exits.
void start(std::function<void()> work, DWORD apartment = COINIT_MULTITHREADED);

// Starts a thread with an event loop, for QObjects that are moved to it. The thread is never stopped and ends with the
// process.
QThread *startEventThread(const QString &name);

// Runs work that must not be interrupted, for example an install. The destructor waits for all threads.
class Tasks
{
public:
    Tasks();
    ~Tasks();
    Q_DISABLE_COPY_MOVE(Tasks)

    void start(std::function<void()> work);
    void wait();

private:
    struct Running;

    std::shared_ptr<Running> m_running;
};

// Runs work on the GUI thread. Can be called from any thread. Does nothing if YASB is exiting.
void post(std::function<void()> work);

// Runs work on the GUI thread and waits for the result. Causes a deadlock if it is called on the GUI thread, or if the
// GUI thread is waiting for the caller. Throws if YASB is exiting.
template<typename Work>
std::invoke_result_t<Work> ask(Work work)
{
    const auto task = std::make_shared<std::packaged_task<std::invoke_result_t<Work>()>>(std::move(work));
    auto answer = task->get_future();
    post([task] { (*task)(); });
    return answer.get();
}

// Must be called in a catch block. Logs the exception and returns the text of a Failure, or failure for all other
// exceptions.
QString caught(const QString &failure);

// Wraps work so that done is called on the GUI thread with the result or an error message. done is not called if owner
// has been destroyed.
template<typename Work, typename Done>
std::function<void()> withAnswer(QObject *owner, Work work, Done done, const QString &failure)
{
    return [owner = QPointer<QObject>(owner), work = std::move(work), done = std::move(done), failure] {
        std::invoke_result_t<Work> result{};
        QString error;
        try {
            result = work();
        } catch (...) {
            error = caught(failure);
        }
        post([owner, done, result = std::move(result), error] {
            if (owner)
                done(result, error);
        });
    };
}

// Runs work on a new thread, see withAnswer()
template<typename Work, typename Done>
void run(QObject *owner, Work work, Done done, const QString &failure, DWORD apartment = COINIT_MULTITHREADED)
{
    start(withAnswer(owner, std::move(work), std::move(done), failure), apartment);
}

// Runs tasks one after another on a single thread, which is started by the first task. When the worker is destroyed,
// the thread still finishes the queued tasks. YASB doesn't wait for it when it exits.
class Worker
{
public:
    Worker();
    ~Worker();
    Q_DISABLE_COPY_MOVE(Worker)

    // Can be called from any thread
    void submit(std::function<void()> work);

private:
    struct Queue;

    std::shared_ptr<Queue> m_queue;
};

} // namespace background
