#include "services/notifications/notification_center.h"

#include "icons/icon_service.h"
#include "win/shell/shell.h"

#include <QUrl>

namespace {

QString fileUrl(const QString &path)
{
    return path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString();
}

QVariantMap entryOf(const Notification &notification)
{
    const ToastContent &content = notification.content;
    const QString &app = notification.app.id;
    return {
        {u"id"_s, qint64(notification.id)},
        {u"appId"_s, app},
        {u"appName"_s, notification.app.name},
        {u"title"_s, notification.texts.value(0)},
        {u"body"_s, notification.texts.mid(1).join(u'\n')},
        {u"attribution"_s, content.attribution},
        {u"time"_s, notification.time},
        {u"icon"_s, app.isEmpty() ? QString() : IconSource::app(app).url(IconService::instance().revision())},
        {u"logo"_s, fileUrl(content.logo)},
        {u"logoCircle"_s, content.logoIsCircle},
        {u"hero"_s, fileUrl(content.hero)},
        {u"image"_s, fileUrl(content.image)},
    };
}

} // namespace

NotificationCenter::NotificationCenter(QObject *parent)
    : NotificationCenter(NotificationService::instance(), parent)
{
}

NotificationCenter::NotificationCenter(NotificationService &service, QObject *parent)
    : QObject(parent)
    , m_service(service)
{
    connect(&m_service, &NotificationService::countChanged, this, &NotificationCenter::countChanged);
    connect(&m_service, &NotificationService::notificationsChanged, this, &NotificationCenter::update);
    connect(&m_doNotDisturb, &DoNotDisturb::statusChanged, this, &NotificationCenter::doNotDisturbChanged);
    // This changes the revision in the icon URLs, so that QML loads them again
    connect(&IconService::instance(), &IconService::changed, this, [this] {
        if (std::ranges::any_of(m_service.notifications(), [](const auto &item) { return !item.app.id.isEmpty(); }))
            update();
    });
    // Another widget may already have loaded the notifications, so show them immediately
    update();
    refresh();
}

void NotificationCenter::activate(const qlonglong &id)
{
    const QList<Notification> &notifications = m_service.notifications();
    const auto found = std::ranges::find(notifications, quint32(id), &Notification::id);
    if (found != notifications.end())
        m_service.open(*found);
}

void NotificationCenter::setDoNotDisturb(bool enabled)
{
    m_doNotDisturb.setStatus(enabled ? u"priority"_s : u"disabled"_s);
}

void NotificationCenter::openNotificationCenter()
{
    win::shellOpen(u"ms-actioncenter:"_s);
}

void NotificationCenter::update()
{
    m_entries.clear();
    for (const Notification &notification : m_service.notifications())
        m_entries.append(entryOf(notification));
    emit notificationsChanged();
}
