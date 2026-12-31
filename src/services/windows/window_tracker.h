#pragma once

#include "services/windows/open_window.h"

#include <QList>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <functional>

// All windows that belong on a taskbar, for all monitors and virtual desktops, in the order they were opened
class WindowTracker : public QObject
{
    Q_OBJECT

public:
    // Returns the ID of a window's app, or an empty string if the window doesn't belong on the taskbar. Runs in the
    // background.
    using FindApp = std::function<QString(const OpenWindow &)>;

    // Returns the instance shared by all widgets. It is created on first use and watches the windows from then on.
    static WindowTracker *instance();
    // Doesn't watch any windows until start() is called. The first object is used as the shared instance, so that tests
    // can create their own.
    explicit WindowTracker(QObject *parent = nullptr);
    explicit WindowTracker(const FindApp &findApp, QObject *parent = nullptr);
    ~WindowTracker() override;
    void start();

    // Leaves out windows whose app hasn't been looked up yet
    QList<OpenWindow> windows() const;
    // Returns null if the window isn't on the taskbar
    const OpenWindow *find(HWND window) const;
    // Returns the oldest window of the app
    const OpenWindow *findApp(const QString &appId) const;

    // Adds or updates a window. If it has no app ID yet, the ID is looked up in the background, and windows() contains
    // the window when that is done. If the lookup takes too long, the window is shown with an unknown app until the
    // result arrives.
    void put(const OpenWindow &window);
    void remove(HWND window);
    // Handles HSHELL_... messages and EVENT_... events of Windows
    void shellMessage(int code, HWND window);
    void windowEvent(DWORD event, HWND window);

Q_SIGNALS:
    void changed();

private:
    void add(HWND window, bool active = false, bool flashing = false);
    void addLater(HWND window, int delay);
    void put(const OpenWindow &window, bool looksAgain);
    void lookUpApp(const OpenWindow &window, bool looksAgain);
    void setApp(HWND window, const QString &appId);
    // Updates the window, or removes it if it no longer belongs on the taskbar
    void update(HWND window);
    void activated(HWND window);

    const FindApp m_findApp;
    QList<OpenWindow> m_windows;
    // Combines the results that arrive at the same time when YASB starts into one changed()
    QTimer m_found;
    QSet<HWND> m_redrawn;
    QTimer m_redraw;
};
