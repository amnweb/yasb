#include "bar/backdrop.h"

#include "bar/bar_window.h"

void Backdrop::setItem(QQuickItem *item)
{
    if (item == m_item)
        return;
    if (m_item)
        disconnect(m_item, nullptr, this, nullptr);
    m_item = item;
    if (item != nullptr)
        connect(item, &QQuickItem::windowChanged, this, &Backdrop::attach);
    attach();
    emit itemChanged();
}

void Backdrop::setBar(QQuickWindow *bar)
{
    if (bar == m_bar)
        return;
    m_bar = bar;
    attach();
    emit barChanged();
}

void Backdrop::attach()
{
    QQuickWindow *const window = m_item ? m_item->window() : nullptr;
    const auto *bar = qobject_cast<BarWindow *>(m_bar);
    if (window == nullptr || window == m_window || bar == nullptr || !bar->config().backdrop
        || !win::hostBackdropSupported())
        return;
    if (m_window)
        disconnect(m_window, nullptr, this, nullptr);
    delete m_backdrop;
    m_window = window;
    m_shown.reset();
    m_backdrop = win::BackdropWindow::create(window);
    if (!m_backdrop)
        return;
    connect(window, &QQuickWindow::afterAnimating, this, &Backdrop::follow);
    connect(window, &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible && m_backdrop) {
            // Reset the opacity, or the blur would be visible immediately when the popup opens again
            m_backdrop->setOpacity(0);
            m_shown.reset();
        }
    });
    follow();
}

void Backdrop::follow()
{
    if (!m_item || !m_window || !m_backdrop || m_item->window() != m_window)
        return;
    const QRectF rect = m_item->mapRectToScene(QRectF(0, 0, m_item->width(), m_item->height()));
    const qreal scale = m_item->width() > 0 ? rect.width() / m_item->width() : 1;
    qreal opacity = m_item->isVisible() ? m_item->opacity() : 0;
    for (const QQuickItem *parent = m_item->parentItem(); parent != nullptr; parent = parent->parentItem())
        opacity *= parent->opacity();
    const Shown shown{QRectF(0, 0, m_window->width(), m_window->height()), rect,
                      m_item->property("radius").toReal() * scale, opacity};
    if (shown == m_shown)
        return;
    m_shown = shown;
    m_backdrop->setShapes(shown.window, {{shown.item, shown.radius}});
    m_backdrop->setOpacity(opacity);
}
