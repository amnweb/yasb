#pragma once

#include "win/windows.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>

// Keeps track of the maximized windows on all monitors while a bar needs it
class MaximizedWindows : public QObject
{
    Q_OBJECT

public:
    static MaximizedWindows *instance();

    void follow(QObject *follower);
    void unfollow(QObject *follower);
    bool isOn(HMONITOR monitor) const;

Q_SIGNALS:
    void changed();

private:
    explicit MaximizedWindows(QObject *parent);
    void focusChanged(HWND window);
    void poll();
    bool update(HWND window);

    // Maximized windows and their monitors
    QHash<HWND, HMONITOR> m_windows;
    HWND m_focused = nullptr;
    QSet<QObject *> m_followers;
    QTimer m_timer;
};
