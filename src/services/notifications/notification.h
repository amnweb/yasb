#pragma once

#include "services/notifications/toast_content.h"

#include <QList>

#include <functional>

struct NotificationApp
{
    // These values are empty if Windows doesn't know the sender
    QString id;
    QString name;
    // The package family name, if the app is packaged
    QString family;
};

struct Notification
{
    quint32 id = 0;
    NotificationApp app;
    // In milliseconds since 1970
    qint64 time = 0;
    QStringList texts;
    // Images are paths of files, or empty if the file doesn't exist on this PC
    ToastContent content;
};

// Adds the content to the notifications. The notification list of Windows only contains the texts. All other data is in
// the history of the app, but without the IDs of the notifications, so they are matched by their texts. Both are sorted
// from newest to oldest. history returns the latest notifications of an app, up to count. image returns the file for
// the source of an image.
void addContents(QList<Notification> &notifications,
                 const std::function<QList<ToastContent>(const QString &appId, qsizetype count)> &history,
                 const std::function<QString(const QString &source, const NotificationApp &app)> &image);
