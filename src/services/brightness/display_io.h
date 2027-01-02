#pragma once

#include "win/windows.h"

#include <QString>

#include <optional>

// Reads and changes the settings of displays. All functions can take a long time, so call them on a background thread.
namespace display {

struct Description
{
    QString name;
    // The connector, for example HDMI
    QString connection;
    bool internal = false;
};
// device is the name of the display in Windows, for example \\.\DISPLAY1
Description describe(HMONITOR monitor, const QString &device);

// The controls of an external monitor (DDC/CI). Values are in percent, or empty if the monitor doesn't respond.
enum class Control : BYTE { Brightness = 0x10, Contrast = 0x12 };
std::optional<int> read(HMONITOR monitor, Control control);
void write(HMONITOR monitor, Control control, int percent);

// The brightness of the internal display from the power plan, in percent
std::optional<int> readPanel();
void writePanel(int percent);

} // namespace display
