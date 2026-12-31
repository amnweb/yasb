#include "bar/auto_hide.h"

#include "bar/bar_window.h"

#include <QCursor>
#include <QEvent>
#include <QGuiApplication>
#include <QQuickItem>
#include <QScreen>

namespace {

constexpr int HIDE_DELAY = 600;

// Finds the window that contains the item a popup was created in, because popups have no transient parent
QWindow *parentWindow(const QWindow *window)
{
    if (window->transientParent() != nullptr)
        return window->transientParent();
    // QWindow::parent() returns the parent window, so call the QObject version
    for (QObject *object = window->QObject::parent(); object != nullptr; object = object->parent()) {
        if (const auto *item = qobject_cast<QQuickItem *>(object))
            return item->window();
    }
    return nullptr;
}

bool belongsTo(const QWindow *window, const QWindow *bar)
{
    const QWindow *parent = parentWindow(window);
    return parent != nullptr && (parent == bar || belongsTo(parent, bar));
}

} // namespace

AutoHide::AutoHide(BarWindow *bar)
    : QObject(bar)
    , m_bar(bar)
    , m_zone(std::make_unique<QWindow>())
{
    m_zone->setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus
                     | Qt::NoDropShadowWindowHint);
    // A layered window passes clicks through where it is fully transparent, so the zone keeps a trace of alpha
    m_zone->setOpacity(0.01);
    m_zone->installEventFilter(this);
    m_bar->installEventFilter(this);
    m_timer.setSingleShot(true);
    m_timer.setInterval(HIDE_DELAY);
    connect(&m_timer, &QTimer::timeout, this, &AutoHide::hideNow);
    QTimer::singleShot(HIDE_DELAY, this, &AutoHide::placeZone);
}

AutoHide::~AutoHide() = default;

void AutoHide::placeZone()
{
    const QScreen *screen = m_bar->screen();
    if (screen == nullptr)
        return;
    QRect zone = screen->geometry();
    const QString &edge = m_bar->config().edge;
    if (edge == u"top"_s)
        zone.setHeight(1);
    else if (edge == u"bottom"_s)
        zone.setTop(zone.bottom());
    else if (edge == u"left"_s)
        zone.setWidth(1);
    else
        zone.setLeft(zone.right());
    m_zone->setGeometry(zone);
    hideSoon();
}

void AutoHide::hideSoon()
{
    m_timer.start();
}

void AutoHide::hideNow()
{
    if (!m_bar->isVisible())
        return;
    if (shouldStay()) {
        hideSoon();
        return;
    }
    m_bar->hideBar();
    m_zone->show();
    m_zone->raise();
}

bool AutoHide::shouldStay() const
{
    const QPoint cursor = QCursor::pos();
    const auto windows = QGuiApplication::topLevelWindows();
    return std::ranges::any_of(windows, [&](const QWindow *window) {
        return window != m_bar && window != m_zone.get() && window->isVisible()
               && (belongsTo(window, m_bar) || window->geometry().contains(cursor));
    });
}

bool AutoHide::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_zone.get()) {
        if (event->type() == QEvent::Enter && !m_bar->isVisible())
            m_bar->showBar();
    } else if (event->type() == QEvent::Enter) {
        m_timer.stop();
    } else if (event->type() == QEvent::Leave && !isBetweenBarAndEdge(QCursor::pos())) {
        hideSoon();
    }
    return false;
}

bool AutoHide::isBetweenBarAndEdge(const QPoint &cursor) const
{
    const QScreen *screen = m_bar->screen();
    if (screen == nullptr)
        return false;
    const QRect area = screen->geometry(), bar = m_bar->geometry();
    QRect gap = area;
    const QString &edge = m_bar->config().edge;
    if (edge == u"top"_s)
        gap.setBottom(bar.top());
    else if (edge == u"bottom"_s)
        gap.setTop(bar.bottom());
    else if (edge == u"left"_s)
        gap.setRight(bar.left());
    else
        gap.setLeft(bar.right());
    return gap.contains(cursor);
}
