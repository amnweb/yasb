#pragma once

#include "services/windows/open_window.h"

#include <QVariantList>

#include <optional>

// The entries that the context menu of a taskbar button offers for some apps, similar to the jump lists of Windows: new
// windows and private windows of browsers, a new window of VS Code, the profiles of Windows Terminal, the pinned
// folders of File Explorer and the content of the Recycle Bin.
//
// Every item is {kind, text, target, arguments} and can have an icon or iconText. kind is window, private, profile,
// folder or explorer. target is the ID of the app to open, see services/windows/app_id.h. The Recycle Bin is {kind,
// items, bytes} and its kind is recycleBin.
struct JumpList
{
    // The name of the app
    QString name;
    QVariantList items;

    // Must not run on the GUI thread, because Explorer or an offline network drive can block it for a long time. COM
    // has to be initialized. If there is a window, the name is taken from its app.
    static JumpList read(const QString &appId, const std::optional<OpenWindow> &window, int iconRevision);
    static QVariantList ofRecycleBin(qint64 items, qint64 bytes);
};
