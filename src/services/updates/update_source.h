#pragma once

#include "services/updates/update_tools.h"

#include <QDateTime>
#include <QObject>
#include <QTimer>

// The updates of a tool. They are checked periodically and shared by all widgets.
class UpdateSource : public QObject
{
    Q_OBJECT

public:
    struct Key
    {
        // The ID of the tool
        QString id;
        // In ms
        int interval = 0;

        auto operator<=>(const Key &) const = default;
    };

    explicit UpdateSource(const Key &key);

    const updates::Tool &tool() const { return m_tool; }
    int interval() const { return m_interval; }
    // The result of the last successful check
    const updates::Found &found() const { return m_found; }
    // Invalid before the first check
    QDateTime checked() const { return m_checked; }
    bool isChecking() const { return m_checking; }
    bool isInstalling() const { return m_installing; }
    QString error() const { return m_error; }

    void check();
    // Installs updates and checks again afterwards. Does nothing if an install is already running.
    void install(const QStringList &ids);

Q_SIGNALS:
    void changed();

private:
    const updates::Tool m_tool;
    const int m_interval;
    updates::Found m_found;
    QDateTime m_checked;
    bool m_checking = false;
    bool m_installing = false;
    // An install has finished during a check, so the result may still contain the old versions
    bool m_isOutdated = false;
    QString m_error;
    QTimer m_next;
};
