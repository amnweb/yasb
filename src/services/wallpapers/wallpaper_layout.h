#pragma once

#include "services/wallpapers/desktop_wallpaper.h"

#include <QImage>

// Calculates the position of wallpapers exactly like Windows. Otherwise the desktop would jump at the end of a
// transition, when the wallpaper of Windows becomes visible. Some details that were found by
// comparing screenshots on Windows 11:
//
// * Windows shows a copy of the picture and scales down very large pictures. Center and tile use the size of this copy.
// * Fill and span cut off one third of the excess at the top and two thirds at the bottom, not half on both sides.
// * With fit and fill, very wide pictures are shown across all monitors.
// * Values are rounded toward zero, including negative ones.
namespace wallpaper_layout {

// Reads a picture and rotates it according to its EXIF data. Returns a null image if it can't be read.
QImage read(const QString &path);

// The size of the copy created by Windows
QSize copySize(const QSize &size, const WallpaperSettings &settings);

// Returns the image for every monitor if all of them have the same wallpaper. The areas are relative to the top left
// corner of the desktop.
QList<QImage> onMonitors(const QImage &picture, const QList<QRect> &monitors, const WallpaperSettings &settings);

} // namespace wallpaper_layout
