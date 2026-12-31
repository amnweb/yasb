#pragma once

#include <QByteArray>
#include <QStringList>

#include <chrono>

// Runs winget and Scoop with PowerShell. These functions block and throw background::Failure.
namespace terminal {

// Quotes a text, so that PowerShell doesn't interpret anything in it
QString quoted(const QString &text);

// Runs commands in a terminal window, where the user can see the output and answer questions. Returns when the window
// was closed.
void run(const QString &title, const QStringList &commands);

// Runs a command without a window and returns its output
QByteArray output(const QString &command, std::chrono::milliseconds patience);

} // namespace terminal
