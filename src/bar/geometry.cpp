#include "bar/geometry.h"

#include "config/config.h"

namespace {

int aligned(int start, int end, int length, const QString &align)
{
    if (align == u"center"_s)
        return start + std::max(0, (end - start - length) / 2);
    if (align == u"right"_s || align == u"bottom"_s)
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
        const int x = config.edge == u"right"_s ? right - thickness - margin.right : screen.x() + margin.left;
        return {x, y, thickness, length};
    }
    const int x = aligned(screen.x() + margin.left, right - margin.right, length, config.align);
    const int y = config.edge == u"bottom"_s ? bottom - thickness - margin.bottom : screen.y() + margin.top;
    return {x, y, length, thickness};
}
