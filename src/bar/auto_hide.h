#pragma once

#include <QObject>
#include <QTimer>
#include <QWindow>

#include <memory>

class BarWindow;

// Hides a bar when the cursor leaves it, and shows it again when the cursor reaches the edge of the screen
class AutoHide : public QObject
{
    Q_OBJECT

public:
    explicit AutoHide(BarWindow *bar);
    ~AutoHide() override;

    // Moves the trigger window to the edge of the screen. It shows the bar when the cursor touches it.
    void placeZone();
    void hideSoon();
    // Whether the cursor is in the gap between the bar and the edge of the screen
    bool isBetweenBarAndEdge(const QPoint &cursor) const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void hideNow();
    bool shouldStay() const;

    BarWindow *m_bar;
    std::unique_ptr<QWindow> m_zone;
    QTimer m_timer;
};
