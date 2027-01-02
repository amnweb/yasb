#pragma once

#include <QObject>
#include <QTimer>

#include <memory>

// Watches the content of the Recycle Bin, shared by all widgets
class RecycleBinMonitor : public QObject
{
    Q_OBJECT

public:
    struct Contents
    {
        qulonglong items = 0;
        qulonglong bytes = 0;

        bool operator==(const Contents &) const = default;
    };

    static RecycleBinMonitor &instance();

    // The content from the last reading. Empty if there are no users.
    const Contents &contents() const { return m_contents; }
    // Watches the Recycle Bin until all users are destroyed
    void join(QObject *user);

    // Windows asks the user for confirmation
    static void empty();

Q_SIGNALS:
    void changed();

private:
    struct StopEvent;

    explicit RecycleBinMonitor(QObject *parent);
    static void watch(const StopEvent &stop, const std::function<void()> &changed);
    void touched();
    void readIfStale();

    int m_users = 0;
    std::shared_ptr<StopEvent> m_stop;
    Contents m_contents;
    QTimer m_cooldown;
    bool m_stale = false;
    bool m_reading = false;
};
