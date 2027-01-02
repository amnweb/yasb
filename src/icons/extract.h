#pragma once

#include "win/windows.h"

#include <QImage>

#include <optional>

// Loads icons from Windows and other programs. All functions return a null image if there is no icon. If a size is
// given, the image is selected like in LoadIconWithScaleDown: the exact size, then the next larger one, then the
// largest one.
namespace icons {

// Loads an icon from an exe, dll or cpl by its index. A negative index is a resource ID.
QImage fromResources(const QString &path, int index, int size);
QImage fromIconFile(const QString &path, int size);
// The icon Explorer shows for a file, folder or app. Above 48 px, the shell adds a frame to icons without a 256 px
// image.
QImage fromShell(const QString &name, int size);
QImage fromStock(int id);
QImage fromHandle(HICON icon);
// The icon of a window. Returns nothing if the window didn't answer in time.
std::optional<QImage> fromWindow(HWND window);
QImage fromWindowClass(HWND window);
// The default icon for apps
QImage defaultApp();

// Scales with a Lanczos filter, which gives sharper icons than Qt's smooth scaling
QImage scaled(const QImage &image, QSize size);
// The part of the image that isn't transparent
QRect drawnArea(const QImage &image);

} // namespace icons
