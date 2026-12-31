#pragma once

#include <QString>

#include <functional>

// Writes the messages of qDebug, qInfo, qWarning and qCritical to yasb.log and the console, and sends them to `yasbc
// log`
namespace logging {

void start(const QString &file, const QString &app, bool alsoToConsole = true);

// Sets a function that is called for every line, on the thread that logged it. The lines contain color codes for a
// terminal. An empty function removes the listener.
void setListener(std::function<void(const QString &)> listener);

} // namespace logging
