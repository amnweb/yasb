#pragma once

#include "services/dnd/do_not_disturb.h"
#include "services/notifications/notification_service.h"

#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The notifications in the Windows notification center, and Do Not Disturb
class NotificationCenter : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The number reported by Windows. It can include notifications that aren't in the list.
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // Sorted from newest to oldest: {id, appId, appName, title, body, attribution, time, icon, logo, logoCircle, hero,
    // image}. time is in milliseconds since 1970. Images are URLs, or empty if there is none.
    Q_PROPERTY(QVariantList notifications READ notifications NOTIFY notificationsChanged)
    // False if the access to notifications is turned off in the Windows settings
    Q_PROPERTY(bool allowed READ allowed NOTIFY notificationsChanged)
    Q_PROPERTY(bool doNotDisturbAvailable READ doNotDisturbAvailable NOTIFY doNotDisturbChanged)
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb NOTIFY doNotDisturbChanged)

public:
    explicit NotificationCenter(QObject *parent = nullptr);
    explicit NotificationCenter(NotificationService &service, QObject *parent = nullptr);

    int count() const { return m_service.count(); }
    QVariantList notifications() const { return m_entries; }
    bool allowed() const { return m_service.isAllowed(); }
    bool doNotDisturbAvailable() const { return m_doNotDisturb.available(); }
    bool doNotDisturb() const { return m_doNotDisturb.active(); }

    Q_INVOKABLE void refresh() { m_service.refresh(); }
    Q_INVOKABLE void clearAll() { m_service.clearAll(); }
    Q_INVOKABLE void clearApp(const QString &appId) { m_service.clearApp(appId); }
    // Notification IDs can be larger than an int in QML
    Q_INVOKABLE void dismiss(const qlonglong &id) { m_service.remove(quint32(id)); }
    Q_INVOKABLE void activate(const qlonglong &id);
    Q_INVOKABLE void setDoNotDisturb(bool enabled);
    Q_INVOKABLE void openNotificationCenter();

Q_SIGNALS:
    void countChanged();
    void notificationsChanged();
    void doNotDisturbChanged();

private:
    void update();

    NotificationService &m_service;
    DoNotDisturb m_doNotDisturb;
    QVariantList m_entries;
};
