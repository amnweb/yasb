#pragma once

#include "win/windows.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <optional>

// Detects whether the context menu of a tray icon is open. The menu belongs to the app, so this has to check the
// windows on the screen.
class TrayMenu : public QObject
{
    Q_OBJECT

public:
    struct Desktop
    {
        // The process of the focused window. Empty while the focus is changing.
        std::optional<DWORD> focusedProcess;
        bool menuShown = false;
        // Whether a normal window of an app, the desktop or the taskbar has the focus
        bool windowInFront = false;
    };

    explicit TrayMenu(QObject *parent);

    bool isOpen() const { return m_open; }
    // Called when an icon of this process was clicked. The menu counts as open until it is certain that none appears.
    void expect(DWORD process);
    // Checks the windows. now is the time since the click in milliseconds.
    void look(const Desktop &desktop, qint64 now);

    static Desktop desktop(DWORD process);
    // isMenu returns whether a window with this class and style is a custom menu of an app. The other function returns
    // whether it is a normal window.
    static bool isMenu(const QString &className, LONG style);
    static bool isNormalWindow(const QString &className, LONG style);

Q_SIGNALS:
    void openChanged();

private:
    void close();

    bool m_open = false;
    bool m_seen = false;
    std::optional<qint64> m_missingSince;
    DWORD m_process = 0;
    QElapsedTimer m_clicked;
    QTimer m_timer;
};
