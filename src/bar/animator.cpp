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
    m_animation.setEasingCurve(QEasingCurve::OutQuad);
    connect(&m_animation, &QPropertyAnimation::finished, this, [this] {
        if (m_animation.direction() == QPropertyAnimation::Forward)
            shown();
        else
            hidden();
    });
}

void BarAnimator::show(bool first)
{
    m_animation.setDirection(QPropertyAnimation::Forward);
    if (isRunning() || m_bar->isVisible())
        return;
    const Type type = m_bar->config().animation.type;
    if (type == Type::None)
        m_bar->show();
    else if (first || type == Type::Fade)
        fade(true);
    else
        slide(true);
}

void BarAnimator::hide()
{
    m_animation.setDirection(QPropertyAnimation::Backward);
    if (isRunning() || !m_bar->isVisible())
        return;
    const Type type = m_bar->config().animation.type;
    if (type == Type::None)
        m_bar->hide();
    else if (type == Type::Fade)
        fade(false);
    else
        slide(false);
}

void BarAnimator::stop()
{
    m_animation.stop();
}

bool BarAnimator::isShown() const
{
    return isRunning() ? m_animation.direction() == QPropertyAnimation::Forward : m_bar->isVisible();
}

void BarAnimator::start(const QByteArray &property, const QVariant &hidden, const QVariant &shown)
{
    m_animation.setPropertyName(property);
    m_animation.setDuration(m_bar->config().animation.duration);
    m_animation.setStartValue(hidden);
    m_animation.setEndValue(shown);
    m_animation.start();
}

void BarAnimator::fade(bool show)
{
    if (show) {
        m_bar->setOpacity(0);
        m_bar->show();
    }
    start("opacity"_ba, 0.0, 1.0);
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
    if (show)
        m_bar->setPosition(hidden.topLeft());
    if (m_bar->config().vertical())
        start("x"_ba, hidden.x(), resting.x());
    else
        start("y"_ba, hidden.y(), resting.y());
    if (show)
        m_bar->show();
}

void BarAnimator::shown()
{
    m_bar->reposition();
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
}
