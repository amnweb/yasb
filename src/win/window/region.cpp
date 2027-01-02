#include "win/window/region.h"

#include <QImage>
#include <QPainter>
#include <QSvgRenderer>

#include <vector>

HRGN win::svgRegion(const QString &path, const QPointF &origin, const QSize &size, qreal scale)
{
    if (size.isEmpty())
        return CreateRectRgn(0, 0, 0, 0);
    // The whole native window, including the area outside the QML item
    const QString svg =
        uR"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %1 %2"><path transform="translate(%3 %4)" d="%5" fill="white"/></svg>)svg"_s
            .arg(size.width() / scale)
            .arg(size.height() / scale)
            .arg(origin.x())
            .arg(origin.y())
            .arg(path.toHtmlEscaped());
    QSvgRenderer renderer(svg.toUtf8());
    if (!renderer.isValid())
        return nullptr;
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        renderer.render(&painter, QRectF(QPointF(), QSizeF(size)));
    }

    std::vector<RECT> rectangles;
    // The index of the first rectangle of the previous rows. If a row is identical, only the height of these rectangles
    // is increased.
    size_t band = 0;
    std::vector<std::pair<int, int>> previous, row;
    for (int y = 0; y < size.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        row.clear();
        for (int x = 0; x < size.width();) {
            while (x < size.width() && qAlpha(line[x]) < 128)
                ++x;
            const int start = x;
            while (x < size.width() && qAlpha(line[x]) >= 128)
                ++x;
            if (x > start)
                row.emplace_back(start, x);
        }
        if (y > 0 && row == previous) {
            for (size_t index = band; index < rectangles.size(); ++index)
                rectangles[index].bottom = y + 1;
            continue;
        }
        band = rectangles.size();
        for (const auto &[start, end] : row)
            rectangles.push_back({start, y, end, y + 1});
        previous = row;
    }
    if (rectangles.empty())
        return CreateRectRgn(0, 0, 0, 0);

    const DWORD bytes = DWORD(rectangles.size() * sizeof(RECT));
    std::vector<std::byte> buffer(sizeof(RGNDATAHEADER) + bytes);
    auto *data = reinterpret_cast<RGNDATA *>(buffer.data());
    data->rdh = {sizeof(RGNDATAHEADER), RDH_RECTANGLES, DWORD(rectangles.size()), bytes,
                 RECT{0, 0, size.width(), size.height()}};
    memcpy(data->Buffer, rectangles.data(), bytes);
    return ExtCreateRegion(nullptr, DWORD(buffer.size()), data);
}
