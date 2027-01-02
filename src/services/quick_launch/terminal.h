#pragma once

#include <QStringList>

// Runs a console program in a new tab of Windows Terminal. If that isn't installed, a console window is used.
void runInTerminal(const QStringList &command, const QString &title = {}, bool asAdmin = false);
