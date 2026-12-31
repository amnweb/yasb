#pragma once

#include "icons/icon_source.h"

#include <QImage>

struct LoadedIcon
{
    // Null if no icon was found
    QImage image;
    // False if the window didn't answer in time and should be asked again later
    bool complete = true;
};

// Loads an icon with the given size in pixels. This waits for Windows and other programs, so widgets have to use
// IconService.
//
// Window: its own icon if it is large enough, then the icon of its app, then the icon of its window class. Process: the
// icon of its app, then the icon of one of its windows. Packaged app: the icon from the shell's list of apps. Desktop
// app: the icon of the file its shortcut points to, then the icon registered for its notifications. File: the icon in
// an exe, dll, cpl or ico file, or the target of a shortcut, .msc file or Control Panel item. All other files use the
// icon from the shell.
LoadedIcon loadIcon(const IconSource &source, int size);
