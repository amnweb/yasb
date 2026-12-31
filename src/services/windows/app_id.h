#pragma once

#include "services/windows/open_window.h"

#include <QStringList>

// Identifies the app of a window and tells what a pinned app opens. It is saved as text and also used in QML:
//
//   aumid:<App User Model ID>       an app with an ID, for example a UWP app
//   explorer:<path or shell name>   a folder in File Explorer, for example explorer:::{CLSID} for the Recycle Bin
//   path:<program>                  any other program
//   path:<program>|<arguments>      a tool of mmc.exe or rundll32.exe, for example the Device Manager
//   window:<handle>                 a window of an unknown app. It can't be pinned.
struct AppId
{
    enum Kind { Unknown, App, Folder, Program };

    Kind kind = Unknown;
    QString value;
    QString arguments;

    static AppId parse(const QString &id);
    static QString ofApp(const QString &appUserModelId) { return u"aumid:"_s + appUserModelId; }
    static QString ofFolder(const QString &path) { return u"explorer:"_s + path; }
    static QString ofWindow(HWND window) { return u"window:%1"_s.arg(quintptr(window)); }

    bool isRecycleBin() const;
};

inline const QString RECYCLE_BIN_CLSID = u"{645FF040-5081-101B-9F08-00AA002F954E}"_s;

// Returns the ID of the app a window belongs to, or an empty string for a prelaunched window. Windows creates those in
// advance for UWP apps that aren't open.
//
// Must not run on the GUI thread, because Explorer or an offline network drive can block it for a long time. COM has to
// be initialized.
QString appIdOf(const OpenWindow &window);
// The name of the app in Windows, or the folder of a File Explorer window. Never empty for a window with a title.
QString appName(const OpenWindow &window);

// Returns the path of the program for comparisons. If it contains a version folder (app-1.2.3 for Electron apps, or the
// folders of Scoop), also returns the path that stays the same after an update.
QStringList programPaths(const QString &program);
