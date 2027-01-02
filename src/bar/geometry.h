#pragma once

#include <QRect>
#include <QRegion>

struct BarConfig;

// The length of the bar without its margins
int barLength(const BarConfig &config, const QRect &screen, int contentLength);
// The position of a bar with this length on the screen
QRect barGeometry(const BarConfig &config, const QRect &screen, int length);
// Makes room for the curves at the ends of an island, which extend beyond the bar by this much
QRect withCurves(const QRect &bar, Qt::Edge edge, int overhang);
// The part of this window that receives clicks: the bar and the two corners with the curves
QRegion clickableRegion(const QSize &window, Qt::Edge edge, int overhang);
