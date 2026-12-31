#pragma once

#include <QString>
#include <QVariantMap>

class QQmlEngine;
class QWindow;

namespace appwindow {

// Shows a window from Yasb's QML files, for example Common/AboutWindow, or activates it if it is already open. Objects
// in properties that have no parent are owned by the window. Returns null and logs the error if the file can't be
// loaded.
QWindow *show(QQmlEngine *engine, const QString &file, const QVariantMap &properties);

// Closes all windows. Must be called while their engine still exists.
void closeAll();

} // namespace appwindow
