#pragma once

#include "win/windows.h"

#include <QPointF>
#include <QSize>

namespace win {

// Creates a window region from an SVG path that starts at origin, for a window with this size in physical pixels. The
// caller owns the region. Returns null if the path is invalid.
HRGN svgRegion(const QString &path, const QPointF &origin, const QSize &size, qreal scale);

} // namespace win
