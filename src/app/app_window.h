#pragma once

#include <QString>
#include <QVariantMap>

class QQmlEngine;
class QWindow;

namespace appwindow {

// Shows a window from a QML module, for example AboutWindow from Yasb.Common, or activates it if it is already open.
// Objects in properties that have no parent are owned by the window. Returns null and logs the error if the window
// can't be loaded.
QWindow *show(QQmlEngine *engine, const QString &module, const QString &type, const QVariantMap &properties);

// Closes all windows. Must be called while their engine still exists.
void closeAll();

} // namespace appwindow
