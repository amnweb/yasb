#pragma once

#include "win/windows.h"

#include <QImage>
#include <QString>
#include <QUuid>

#include <optional>

// A message from an app about its tray icon (Shell_NotifyIcon). Only the fields set in flags are valid.
struct TrayMessage
{
    // NIM_ADD, NIM_MODIFY, NIM_DELETE or NIM_SETVERSION
    DWORD kind = 0;
    // NIF_...
    DWORD flags = 0;
    // An icon is identified by its GUID, or by its window and ID
    HWND window = nullptr;
    UINT number = 0;
    QUuid guid;
    // The program of the app. Empty if YASB can't read it.
    QString program;
    // The message for clicks and its version. 0 if they are not set.
    UINT callback = 0;
    UINT version = 0;
    DWORD state = 0;
    // The bits of state that should be changed
    DWORD stateMask = 0;
    QString tip;
    // Null if the icon is empty
    QImage image;

    // Reads the data of the WM_COPYDATA message that Shell_NotifyIcon sends to the taskbar. If image is set, the icon
    // handle isn't used, because it may no longer be valid.
    static std::optional<TrayMessage> read(QByteArrayView data, const QImage &image = {});
};
