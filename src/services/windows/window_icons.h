#pragma once

#include <QList>
#include <QVariantMap>

// A window on a workspace of a tiling window manager
struct WorkspaceWindow
{
    qint64 handle = 0;
    QString title;
    bool floating = false;
};

// Returns the icons of the windows on a workspace for QML: [{hwnd, title, source}]. source is the URL of an image.
// options contains {maxIcons, hideDuplicates, hideFloating}. Windows of the same process count as duplicates.
QVariantList windowIcons(const QList<WorkspaceWindow> &windows, const QVariantMap &options);
