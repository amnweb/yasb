#pragma once

#include <QStringList>

namespace wallpaper_files {

// The file extensions of all pictures that Windows supports as wallpaper
QStringList types();
// Returns all pictures in the folders and their subfolders, sorted like in File Explorer
QStringList in(const QStringList &folders);

} // namespace wallpaper_files
