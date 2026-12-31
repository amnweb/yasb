#include "services/notifications/notification.h"

#include <QHash>

void addContents(QList<Notification> &notifications,
                 const std::function<QList<ToastContent>(const QString &appId, qsizetype count)> &history,
                 const std::function<QString(const QString &source, const NotificationApp &app)> &image)
{
    QHash<QString, qsizetype> counts;
    for (const Notification &notification : std::as_const(notifications))
        ++counts[notification.app.id];
    QHash<QString, QList<ToastContent>> contents;
    for (Notification &notification : notifications) {
        const QString &app = notification.app.id;
        if (app.isEmpty())
            continue;
        if (!contents.contains(app))
            contents[app] = history(app, counts[app]);
        QList<ToastContent> &ofApp = contents[app];
        const auto found = std::ranges::find(ofApp, notification.texts, &ToastContent::texts);
        if (found == ofApp.end())
            continue;
        // Every entry is only used once, so that another notification with the same text gets the next one
        notification.content = *found;
        ofApp.erase(found);
        ToastContent &content = notification.content;
        if (content.time.isValid())
            notification.time = content.time.toMSecsSinceEpoch();
        for (QString *source : {&content.logo, &content.hero, &content.image})
            *source = source->isEmpty() ? QString() : image(*source, notification.app);
    }
}
