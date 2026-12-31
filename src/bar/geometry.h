#pragma once

#include <QRect>

struct BarConfig;

// The length of the bar without its margins
int barLength(const BarConfig &config, const QRect &screen, int contentLength);
// The position of a bar with this length on the screen
QRect barGeometry(const BarConfig &config, const QRect &screen, int length);
