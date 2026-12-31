#pragma once

#include <QString>
#include <QUuid>

#include <optional>

namespace win {

// A shortcut (.lnk file)
struct Shortcut
{
    QString target;
    QString arguments;
    QString directory;
    QString description;
    // The file of the icon, if one is set
    QString iconFile;
    int iconIndex = 0;
    // The App User Model ID for the windows of the app, if one is set
    QString appId;
    // The COM class that handles clicks on notifications of the app, if one is set
    QUuid toastActivator;
};

// COM must be initialized on this thread
std::optional<Shortcut> readShortcut(const QString &path);

} // namespace win
