#pragma once

#include "core/background.h"

#include <QHash>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>

// Reads something periodically on a single thread for all widgets that need it. The thread runs while there is at least
// one user, and it uses the shortest requested interval.
template<typename Data>
class Poller
{
public:
    using Read = std::function<Data()>;
    using Show = std::function<void(const Data &)>;

    // open is called on the polling thread and returns the function that reads the data. Everything owned by that
    // function is also destroyed there.
    explicit Poller(std::function<Read()> open)
        : m_open(std::move(open))
    {
    }

    // Calls show with the last result, if there is one, and with every new result
    void join(QObject *user, int interval, Show show)
    {
        if (!m_users.contains(user))
            QObject::connect(user, &QObject::destroyed, [this, user] { leave(user); });
        m_users.insert(user, {interval, show});
        if (m_last)
            show(*m_last);
        if (m_thread == nullptr)
            startThread();
        else
            wake();
    }

    // Changes the interval of an existing user
    void setInterval(QObject *user, int interval)
    {
        if (const auto found = m_users.find(user); found != m_users.end()) {
            found->interval = interval;
            wake();
        }
    }

    // Reads immediately instead of waiting for the interval
    void readNow() { wake(true); }

    void leave(QObject *user)
    {
        m_users.remove(user);
        wake();
        if (m_users.isEmpty()) {
            m_thread.reset();
            m_last.reset();
        }
    }

private:
    struct User
    {
        int interval;
        Show show;
    };
    struct Thread
    {
        std::mutex mutex;
        std::condition_variable changed;
        int interval = 0;
        bool now = false;
        bool stopped = false;
    };

    int shortestInterval() const
    {
        int shortest = std::numeric_limits<int>::max();
        for (const User &user : m_users)
            shortest = std::min(shortest, user.interval);
        return shortest;
    }

    void wake(bool now = false)
    {
        if (m_thread == nullptr)
            return;
        {
            const std::lock_guard lock(m_thread->mutex);
            m_thread->stopped = m_users.isEmpty();
            m_thread->interval = shortestInterval();
            m_thread->now |= now;
        }
        m_thread->changed.notify_one();
    }

    void startThread()
    {
        const auto thread = m_thread = std::make_shared<Thread>();
        thread->interval = shortestInterval();
        background::start([this, thread, open = m_open] {
            const Read read = open();
            std::unique_lock lock(thread->mutex);
            while (!thread->stopped) {
                thread->now = false;
                lock.unlock();
                const auto started = std::chrono::steady_clock::now();
                background::post([this, thread, data = read()] {
                    // Ignore results from a thread that has been stopped in the meantime
                    if (m_thread == thread)
                        publish(data);
                });
                lock.lock();
                while (!thread->stopped && !thread->now
                       && thread->changed.wait_until(lock, started + std::chrono::milliseconds(thread->interval))
                              == std::cv_status::no_timeout) {
                }
            }
        });
    }

    void publish(const Data &data)
    {
        m_last = data;
        // Use a copy, because a result can create or delete widgets
        const auto users = m_users;
        for (auto user = users.begin(); user != users.end(); ++user) {
            if (m_users.contains(user.key()))
                user->show(data);
        }
    }

    std::function<Read()> m_open;
    QHash<QObject *, User> m_users;
    std::shared_ptr<Thread> m_thread;
    std::optional<Data> m_last;
};

// Connects a widget to a Poller. It limits the interval to a valid range and joins after QML has set the properties.
template<typename Data>
class Polling
{
public:
    Polling(QObject *owner, Poller<Data> &poller, int interval, int shortest, typename Poller<Data>::Show show)
        : m_owner(owner)
        , m_poller(poller)
        , m_interval(interval)
        , m_shortest(shortest)
    {
        QTimer::singleShot(0, owner, [this, show = std::move(show)] { m_poller.join(m_owner, m_interval, show); });
    }

    int interval() const { return m_interval; }

    // Returns whether the interval has changed
    bool setInterval(int interval)
    {
        interval = std::clamp(interval, m_shortest, LONGEST);
        if (interval == m_interval)
            return false;
        m_interval = interval;
        m_poller.setInterval(m_owner, interval);
        return true;
    }

private:
    static constexpr int LONGEST = 60'000;

    QObject *m_owner;
    Poller<Data> &m_poller;
    int m_interval;
    int m_shortest;
};
