#include "services/taskbar/window_thumbnail.h"

#include <QDebug>
#include <QQuickWindow>

namespace {

RECT toRect(const QRect &rect)
{
    return {rect.left(), rect.top(), rect.left() + rect.width(), rect.top() + rect.height()};
}

// Round the corners instead of the size, otherwise there could be gaps
QRect rounded(const QRectF &rect)
{
    const QPoint first(qRound(rect.left()), qRound(rect.top())), last(qRound(rect.right()), qRound(rect.bottom()));
    return QRect(first, QSize(last.x() - first.x(), last.y() - first.y()));
}

} // namespace

WindowThumbnail::WindowThumbnail(QQuickItem *parent)
    : QQuickItem(parent)
{
    connect(this, &QQuickItem::windowChanged, this, &WindowThumbnail::attach);
    connect(this, &QQuickItem::visibleChanged, this, &WindowThumbnail::place);
}

WindowThumbnail::~WindowThumbnail()
{
    // The destructor of QQuickItem removes the item from its window, which must not call this class any more
    disconnect(this, nullptr, this, nullptr);
    release();
}

void WindowThumbnail::setHwnd(int hwnd)
{
    if (hwnd == m_hwnd)
        return;
    m_hwnd = hwnd;
    emit hwndChanged();
    connectSource();
}

void WindowThumbnail::attach(QQuickWindow *window)
{
    if (m_window != nullptr)
        disconnect(m_window, nullptr, this, nullptr);
    m_window = window;
    // The item gets no signal when a parent moves or fades, so check its position in every frame
    if (window != nullptr)
        connect(window, &QQuickWindow::afterAnimating, this, &WindowThumbnail::place);
    connectSource();
}

void WindowThumbnail::connectSource()
{
    release();
    const HWND source = reinterpret_cast<HWND>(qintptr(m_hwnd));
    if (m_window == nullptr || !IsWindow(source)) {
        setSourceSize({0, 0});
        return;
    }
    const HRESULT result = DwmRegisterThumbnail(reinterpret_cast<HWND>(m_window->winId()), source, &m_thumbnail);
    if (FAILED(result)) {
        qWarning().noquote() << "Could not show a thumbnail of window" << m_hwnd << "-"
                             << win::errorText(DWORD(result));
        m_thumbnail = nullptr;
        setSourceSize({0, 0});
        return;
    }
    readSourceSize();
    place();
}

void WindowThumbnail::release()
{
    if (m_thumbnail != nullptr)
        DwmUnregisterThumbnail(m_thumbnail);
    m_thumbnail = nullptr;
    m_place.reset();
}

void WindowThumbnail::readSourceSize()
{
    SIZE size;
    if (SUCCEEDED(DwmQueryThumbnailSourceSize(m_thumbnail, &size)))
        setSourceSize({size.cx, size.cy});
}

void WindowThumbnail::setSourceSize(QSize size)
{
    if (size == m_source)
        return;
    m_source = size;
    emit sourceSizeChanged();
}

void WindowThumbnail::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    place();
}

void WindowThumbnail::place()
{
    if (m_thumbnail == nullptr || m_window == nullptr)
        return;
    // The size of the other window can change at any time
    readSourceSize();
    const QRectF whole = mapRectToScene(boundingRect());
    QRectF shown = whole;
    qreal transparency = opacity();
    for (const QQuickItem *parent = parentItem(); parent != nullptr; parent = parent->parentItem()) {
        transparency *= parent->opacity();
        if (parent->clip())
            shown = shown.intersected(parent->mapRectToScene(parent->boundingRect()));
    }
    const qreal scale = m_window->devicePixelRatio();
    Place place{.visible = isVisible() && !shown.isEmpty(), .opacity = qRound(transparency * 255)};
    if (!shown.isEmpty()) {
        const qreal x = m_source.width() / whole.width(), y = m_source.height() / whole.height();
        place.destination = rounded({shown.topLeft() * scale, shown.size() * scale});
        place.source = rounded({(shown.left() - whole.left()) * x, (shown.top() - whole.top()) * y, shown.width() * x,
                                shown.height() * y});
    }
    if (place == m_place)
        return;
    m_place = place;
    const DWM_THUMBNAIL_PROPERTIES properties{
        .dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE | DWM_TNP_VISIBLE | DWM_TNP_OPACITY
                   | DWM_TNP_SOURCECLIENTAREAONLY,
        .rcDestination = toRect(place.destination),
        .rcSource = toRect(place.source),
        .opacity = BYTE(place.opacity),
        .fVisible = place.visible,
        .fSourceClientAreaOnly = FALSE,
    };
    DwmUpdateThumbnailProperties(m_thumbnail, &properties);
}
