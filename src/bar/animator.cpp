#include "bar/animator.h"

#include "bar/auto_hide.h"
#include "bar/bar_window.h"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>

using Type = BarAnimation::Type;

BarAnimator::BarAnimator(BarWindow *bar)
    : m_bar(bar)
{
    m_animation.setTargetObject(bar);
    connect(&m_animation, &QPropertyAnimation::finished, this, [this] {
        if (m_showing)
            shown();
        else
            hidden();
    });
}

void BarAnimator::show(bool first)
{
    const Type type = m_bar->config().animation.type;
    if (type == Type::None) {
        m_bar->show();
        return;
    }
    if (isRunning()) {
        m_pending = Pending::Show;
        return;
    }
    if (m_bar->isVisible())
        return;
    m_pending = Pending::None;
    if (first || type == Type::Fade)
        fade(true);
    else
        slide(true);
}

void BarAnimator::hide()
{
    const Type type = m_bar->config().animation.type;
    if (type == Type::None) {
        m_bar->hide();
        return;
    }
    if (isRunning()) {
        m_pending = Pending::Hide;
        return;
    }
    m_pending = Pending::None;
    if (type == Type::Fade)
        fade(false);
    else
        slide(false);
}

void BarAnimator::stop()
{
    m_pending = Pending::None;
    m_animation.stop();
}

bool BarAnimator::isShown() const
{
    if (!isRunning())
        return m_bar->isVisible();
    return m_pending == Pending::None ? m_showing : m_pending == Pending::Show;
}

void BarAnimator::start(const QByteArray &property, const QVariant &from, const QVariant &to, bool show)
{
    m_showing = show;
    m_animation.setPropertyName(property);
    m_animation.setDuration(m_bar->config().animation.duration);
    m_animation.setStartValue(from);
    m_animation.setEndValue(to);
    m_animation.setEasingCurve(show ? QEasingCurve::OutQuad : QEasingCurve::InQuad);
}

void BarAnimator::fade(bool show)
{
    start("opacity"_ba, show ? 0.0 : 1.0, show ? 1.0 : 0.0, show);
    if (show) {
        m_bar->setOpacity(0);
        m_bar->show();
    }
    m_animation.start();
}

void BarAnimator::slide(bool show)
{
    m_bar->reposition();
    const QRect resting = m_bar->geometry();
    const QScreen *screen = m_bar->screen();
    if (screen == nullptr) {
        fade(show);
        return;
    }
    const QRect area = screen->geometry();
    const Qt::Edge edge = m_bar->config().edge;
    QRect hidden = resting;
    if (edge == Qt::TopEdge)
        hidden.moveTop(area.y() - resting.height());
    else if (edge == Qt::BottomEdge)
        hidden.moveTop(area.y() + area.height());
    else if (edge == Qt::LeftEdge)
        hidden.moveLeft(area.x() - resting.width());
    else
        hidden.moveLeft(area.x() + area.width());

    // If there is another screen next to this edge, a sliding bar would be visible there, so fade it instead
    const auto screens = QGuiApplication::screens();
    if (std::ranges::any_of(screens, [&](const QScreen *other) { return other->geometry().intersects(hidden); })) {
        fade(show);
        return;
    }
    const bool vertical = m_bar->config().vertical();
    const QRect &from = show ? hidden : resting, &to = show ? resting : hidden;
    if (show)
        m_bar->setPosition(hidden.topLeft());
    start(vertical ? "x"_ba : "y"_ba, vertical ? from.x() : from.y(), vertical ? to.x() : to.y(), show);
    m_animation.start();
    if (show && !m_bar->isVisible())
        m_bar->show();
}

void BarAnimator::shown()
{
    m_bar->reposition();
    runPending();
    if (AutoHide *autoHide = m_bar->autoHide()) {
        const QPoint cursor = QCursor::pos();
        if (!m_bar->geometry().contains(cursor) && !autoHide->isBetweenBarAndEdge(cursor))
            autoHide->hideSoon();
    }
}

void BarAnimator::hidden()
{
    m_bar->hide();
    m_bar->setOpacity(1);
    m_bar->reposition();
    runPending();
}

void BarAnimator::runPending()
{
    const Pending pending = std::exchange(m_pending, Pending::None);
    if (pending == Pending::Show && !m_bar->isVisible())
        show();
    else if (pending == Pending::Hide && m_bar->isVisible())
        hide();
}
