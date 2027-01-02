#pragma once

#include <QObject>
#include <QPropertyAnimation>

class BarWindow;

// Shows and hides a bar with the animation from its config
class BarAnimator : public QObject
{
    Q_OBJECT

public:
    explicit BarAnimator(BarWindow *bar);

    // When a bar is shown for the first time it always fades in, because it doesn't have a position to slide from yet
    void show(bool first = false);
    void hide();
    void stop();
    // Whether the bar is visible once the running animation has finished
    bool isShown() const;

private:
    enum class Pending { None, Show, Hide };

    bool isRunning() const { return m_animation.state() == QPropertyAnimation::Running; }
    void fade(bool show);
    void slide(bool show);
    void start(const QByteArray &property, const QVariant &from, const QVariant &to, bool show);
    void shown();
    void hidden();
    void runPending();

    BarWindow *m_bar;
    QPropertyAnimation m_animation;
    bool m_showing = false;
    // The action that was requested while an animation was running
    Pending m_pending = Pending::None;
};
