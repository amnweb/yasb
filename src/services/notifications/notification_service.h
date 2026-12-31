#pragma once

#include "services/notifications/notification.h"

#include <QObject>

// The notification center of Windows, shared by all widgets. No function blocks, and results are sent as signals. Tests
// use their own implementation.
class NotificationService : public QObject
{
    Q_OBJECT

public:
    // Created on first use. From then on it watches for changes.
    static NotificationService &instance();

    // The number reported by Windows. It can include notifications that aren't in the list.
    int count() const { return m_count; }
    // Sorted from newest to oldest
    const QList<Notification> &notifications() const { return m_notifications; }
    // False if the access to notifications is turned off in the Windows settings
    bool isAllowed() const { return m_allowed; }

    virtual void refresh() = 0;
    virtual void clearAll() = 0;
    virtual void clearApp(const QString &appId) = 0;
    virtual void remove(quint32 id) = 0;
    // Also removes the notification if the app has opened it
    virtual void open(const Notification &notification) = 0;

Q_SIGNALS:
    void countChanged();
    void notificationsChanged();

protected:
    using QObject::QObject;
    void setCount(int count);
    void setNotifications(const QList<Notification> &notifications, bool allowed);

private:
    int m_count = 0;
    QList<Notification> m_notifications;
    bool m_allowed = true;
};
