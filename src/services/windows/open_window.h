#pragma once

#include "win/windows.h"

#include <QString>
#include <QVariantMap>

// A window of another app that is shown on the taskbar
struct OpenWindow
{
    HWND handle = nullptr;
    // The ID of its app, see services/windows/app_id.h. Empty until it has been looked up.
    QString appId;
    QString title;
    QString className;
    DWORD processId = 0;
    // The path of the program. Empty if YASB can't read it.
    QString program;
    HMONITOR monitor = nullptr;
    // Whether the window has the focus
    bool active = false;
    bool flashing = false;
    bool minimized = false;
    bool canMinimize = true;
    // Hidden by Windows, for example because it is on another virtual desktop
    bool cloaked = false;

    // Reads the current state of the window. The app isn't set.
    static OpenWindow read(HWND window);
    // Updates all values that are read from the window itself
    void refresh();

    // The file name of the program, for example notepad.exe
    QString process() const;
    // UWP windows can be hidden or have no title for a moment while the app starts
    bool isUwpApp() const;
    // Whether this could be a window that Windows created in advance for a UWP app that isn't open. A window on another
    // virtual desktop looks the same, and only the shell can tell them apart, see appIdOf().
    bool canBePrelaunched() const;
    // Whether the window would be shown on the Windows taskbar of any desktop
    bool belongsOnTaskbar() const;

    // The data for QML: {hwnd, appId, title, icon, process, className, active, flashing, minimized, cloaked,
    // canMinimize}. icon is the URL of an image.
    QVariantMap toMap(int iconRevision) const;
    // QML uses numbers for window handles. They only have 32 bits.
    int number() const { return int(reinterpret_cast<qintptr>(handle)); }
    static HWND handleOf(int number) { return reinterpret_cast<HWND>(qintptr(number)); }

    bool operator==(const OpenWindow &) const = default;
};
