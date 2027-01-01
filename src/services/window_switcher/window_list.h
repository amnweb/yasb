#pragma once

#include <QObject>
#include <QVariantList>
#include <QWindow>
#include <QtQmlIntegration/qqmlintegration.h>

class WindowTracker;

// All windows that belong on a taskbar, including windows on other virtual desktops. It can also activate and close
// them.
class WindowList : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Sorted from front to back: {hwnd, appId, title, icon, process, className, active, flashing, minimized, cloaked,
    // canMinimize}. Cloaked windows are on other virtual desktops.
    Q_PROPERTY(QVariantList windows READ windows NOTIFY windowsChanged)

public:
    explicit WindowList(QObject *parent = nullptr);

    QVariantList windows() const { return m_windows; }

    // Whether the window or one of its dialogs has the focus
    Q_INVOKABLE bool inFront(int hwnd);
    // Activates a window and restores it if it is minimized. If it has an open dialog, the dialog is activated.
    Q_INVOKABLE void switchTo(int hwnd);
    // Closes a window in the same way as its close button
    Q_INVOKABLE void close(int hwnd);
    // The modifier keys that are currently pressed, as Qt.KeyboardModifier flags
    Q_INVOKABLE int keyboardModifiers();
    // Activates a window of YASB. This is needed for a popup that was opened with a hotkey.
    Q_INVOKABLE void takeFocus(QWindow *window);

Q_SIGNALS:
    void windowsChanged();

private:
    void publish();

    WindowTracker *m_tracker;
    QVariantList m_windows;
};

// Restores and shows a window together with its owner, and activates it. Must be called on the GUI thread.
void switchToWindow(HWND window);
