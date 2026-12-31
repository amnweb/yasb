#pragma once

#include "win/windows.h"

#include <QList>
#include <QString>

// Information about other processes and programs. The results are empty or null if there is none or Windows doesn't
// allow the access.
namespace win {

struct RunningProcess
{
    DWORD id;
    DWORD parent;
    // The file name, for example notepad.exe
    QString program;
};
QList<RunningProcess> runningProcesses();
bool isProcessRunning(const QString &program);

QString processPath(DWORD process);
// Finds a visible top-level window with a title
HWND processWindow(DWORD process);
DWORD windowProcess(HWND window);

QString processCommandLine(DWORD process);
// The working set in bytes
quint64 processMemory(DWORD process);
// Ends the process immediately. Returns false if Windows doesn't allow it.
bool endProcess(DWORD process);

// The security identifier (SID) of the current user, or an empty string on failure
QString userSid();

// The App User Model ID of a process or window. Packaged apps always have one, and desktop apps can set their own.
QString processAppId(DWORD process);
QString windowAppId(HWND window);

// The name of the packaged app, or the file description of the exe
QString processAppName(DWORD process);
// The name of a packaged app in the Start menu, by its App User Model ID
QString packagedAppName(const QString &appId);
// Reads a value such as FileDescription or ProductName in the first language of the file
QString fileVersionString(const QString &path, const QString &name);

struct PackageApp
{
    QString name;
    // The ID of the only app in the package, or of the app with the same name as the package
    QString appId;
};
PackageApp packageApp(const QString &family);
// The name and publisher of a package, for example Spotify - Spotify AB
QString packageDescription(const QString &family);

} // namespace win
