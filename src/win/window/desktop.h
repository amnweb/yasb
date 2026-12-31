#pragma once

#include "win/windows.h"

#include <QList>
#include <QMap>
#include <QString>

class QScreen;

// Windows of other apps, and the monitors they are on
namespace win {

QString windowTitle(HWND window);
QString className(HWND window);
DWORD processId(HWND window);
bool isCloaked(HWND window);
QList<HWND> topLevelWindows();
// Whether the window belongs to the Windows shell, for example the desktop or the taskbar
bool isShellWindow(HWND window);

HMONITOR monitorOf(const QScreen *screen);
// Returns null if there is no screen with this name
HMONITOR monitorNamed(const QString &screen);
// Returns the monitor of the screen with this name, or the primary monitor if the name is empty
HMONITOR barMonitor(const QString &screen);
// Returns the screen for target: the one with the active window (active), the one with the mouse (cursor) or the
// primary one (primary)
QScreen *targetScreen(const QString &target);
// Returns the path of the monitor for every display device. Windows can assign the devices to different monitors after
// sleep.
QMap<QString, QString> displayMonitors();

} // namespace win
