#pragma once

#include "win/windows.h"

#include <QHash>
#include <QObject>
#include <QTimer>

class BarWindow;

// Tells the bars about fullscreen apps, changes made by other app bars, and restarts of Explorer
class AppBars : public QObject
{
    Q_OBJECT

public:
    static AppBars *instance();

    void add(BarWindow *bar);
    void remove(BarWindow *bar);
    // Ignores the next TaskbarCreated message, because it was sent by YASB itself and not by Explorer
    void ignoreTaskbarCreated();

private:
    struct Entry
    {
        BarWindow *bar;
        // False while a fullscreen app covers the bar
        bool onTop = true;
    };

    explicit AppBars(QObject *parent);
    void fullscreenChanged(HWND window, bool opened);
    void addAgain();

    QHash<HWND, Entry> m_bars;
    QTimer m_reclaim;
    QTimer m_addAgain;
    bool m_ignoring = false;
};
