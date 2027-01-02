#include "bar/geometry.h"

#include "config/config.h"

namespace {

int aligned(int start, int end, int length, BarConfig::Align align)
{
    if (align == BarConfig::Align::Center)
        return start + std::max(0, (end - start - length) / 2);
    if (align == BarConfig::Align::End)
        return std::max(end - length, start);
    return std::min(start, end - length);
}

} // namespace

int barLength(const BarConfig &config, const QRect &screen, int contentLength)
{
    const BarMargin &margin = config.margin;
    const int full = config.vertical() ? screen.height() : screen.width();
    const int available = full - (config.vertical() ? margin.top + margin.bottom : margin.left + margin.right);
    int length = config.length.value;
    if (config.length.unit == BarLength::Unit::Auto)
        length = contentLength;
    else if (config.length.unit == BarLength::Unit::Percent)
        length = int(qint64(full) * config.length.value / 100);
    return std::max(0, std::min(length, available));
}

QRect barGeometry(const BarConfig &config, const QRect &screen, int length)
{
    const BarMargin &margin = config.margin;
    const int thickness = config.thickness;
    const int right = screen.x() + screen.width(), bottom = screen.y() + screen.height();
    if (config.vertical()) {
        const int y = aligned(screen.y() + margin.top, bottom - margin.bottom, length, config.align);
        const int x = config.edge == Qt::RightEdge ? right - thickness - margin.right : screen.x() + margin.left;
        return {x, y, thickness, length};
    }
    const int x = aligned(screen.x() + margin.left, right - margin.right, length, config.align);
    const int y = config.edge == Qt::BottomEdge ? bottom - thickness - margin.bottom : screen.y() + margin.top;
    return {x, y, length, thickness};
}

QRect withCurves(const QRect &bar, Qt::Edge edge, int overhang)
{
    if (edge == Qt::TopEdge)
        return bar.adjusted(0, 0, 0, overhang);
    if (edge == Qt::BottomEdge)
        return bar.adjusted(0, -overhang, 0, 0);
    if (edge == Qt::LeftEdge)
        return bar.adjusted(0, 0, overhang, 0);
    return bar.adjusted(-overhang, 0, 0, 0);
}

QRegion clickableRegion(const QSize &window, Qt::Edge edge, int overhang)
{
    const int width = window.width(), height = window.height();
    const QSize corner(overhang, overhang);
    QRegion region;
    if (edge == Qt::LeftEdge || edge == Qt::RightEdge) {
        const int x = edge == Qt::RightEdge ? 0 : width - overhang;
        region = QRect(edge == Qt::RightEdge ? overhang : 0, 0, width - overhang, height);
        region += QRect(QPoint(x, 0), corner);
        region += QRect(QPoint(x, height - overhang), corner);
    } else {
        const int y = edge == Qt::BottomEdge ? 0 : height - overhang;
        region = QRect(0, edge == Qt::BottomEdge ? overhang : 0, width, height - overhang);
        region += QRect(QPoint(0, y), corner);
        region += QRect(QPoint(width - overhang, y), corner);
    }
    return region;
}
