#pragma once

#include <QObject>
#include <QPropertyAnimation>

class BarWindow;

// Shows and hides a bar with the animation from its config. A running animation turns around.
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
    bool isRunning() const { return m_animation.state() == QPropertyAnimation::Running; }
    void fade(bool show);
    void slide(bool show);
    void start(const QByteArray &property, const QVariant &hidden, const QVariant &shown);
    void shown();
    void hidden();

    BarWindow *m_bar;
    // Runs forward to show the bar and backward to hide it
    QPropertyAnimation m_animation;
};
