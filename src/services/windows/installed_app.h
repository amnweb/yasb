#pragma once

#include "win/windows.h"

#include <QString>

// Functions for apps by their App User Model ID. They call the shell and other programs, so don't use them on the GUI
// thread. They need COM.

// An app in the shell's list of apps, for example a website that was installed in a browser. All members are empty if
// it doesn't exist.
struct ShellApp
{
    QString name;
    // The file name of the program that is started, if it is one
    QString program;

    explicit ShellApp(const QString &id);
};

// Some apps use the name of their program as ID
bool isProgramId(const QString &id);
// Returns the process that uses this ID or has a window with it, or 0
DWORD processOfApp(const QString &id);
// Returns the file name of the program. For the helper process of installed websites, this is Edge.
QString appProgram(DWORD process);
// Returns the file name of the program that owns the windows of the app. Empty if it can't be found.
QString programOfApp(const QString &id);

// Activates the window of the app. If no window has this ID, a window of the program is used. Returns false if there is
// none.
bool showAppWindow(const QString &id, const QString &program);
