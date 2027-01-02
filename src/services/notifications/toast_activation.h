#pragma once

#include "services/notifications/notification.h"

#include <QUuid>

// Does the same as clicking the notification in Windows. If the notification has no action, the app is opened. Returns
// false if there was nothing to open. This calls the app, so don't use it on the GUI thread. Needs COM.
bool openNotification(const Notification &notification);

// Whether launch is a link. file: URLs are not treated as links, because the sender could use any path.
bool isLink(const QString &launch);
// Finds the COM class that handles notification clicks for an app, or returns null. It is registered in the registry,
// in the app's shortcut in the Start menu or in the manifest of its package.
QUuid activatorOf(const QString &appId);
// Reads the class from the manifest
QUuid manifestActivator(const QString &folder, const QString &app);
