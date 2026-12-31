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

private:
    enum class Pending { None, Show, Hide };

    bool isRunning() const;
    void fade(bool show);
    void slide(bool show);
    void start(const QByteArray &property, const QVariant &from, const QVariant &to, bool show);
    void shown();
    void hidden();
    void runPending();

    BarWindow *m_bar;
    QPropertyAnimation *m_animation = nullptr;
    // The action that was requested while an animation was running
    Pending m_pending = Pending::None;
};
