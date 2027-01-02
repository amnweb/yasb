#include "services/window_switcher/window_list.h"

#include "icons/icon_service.h"
#include "services/windows/window_tracker.h"
#include "win/window/desktop.h"
#include "win/window/window_actions.h"

#include <QGuiApplication>
#include <QTimer>

WindowList::WindowList(QObject *parent)
    : QObject(parent)
    , m_tracker(WindowTracker::instance())
{
    connect(m_tracker, &WindowTracker::changed, this, &WindowList::publish);
    connect(&IconService::instance(), &IconService::changed, this, &WindowList::publish);
    publish();
}

void WindowList::publish()
{
    const QList<HWND> order = win::topLevelWindows();
    const auto place = [&](const OpenWindow &window) {
        const qsizetype index = order.indexOf(window.handle);
        return index < 0 ? order.size() : index;
    };
    QList<OpenWindow> sorted = m_tracker->windows();
    std::ranges::stable_sort(sorted, {}, place);
    QVariantList windows;
    for (const OpenWindow &window : std::as_const(sorted))
        windows.append(window.toMap(IconService::instance().revision()));
    if (windows != m_windows) {
        m_windows = windows;
        emit windowsChanged();
    }
}

bool WindowList::inFront(int hwnd)
{
    return win::isInFront(win::ownerWindow(OpenWindow::handleOf(hwnd)));
}

void WindowList::switchTo(int hwnd)
{
    switchToWindow(OpenWindow::handleOf(hwnd));
}

void switchToWindow(HWND window)
{
    if (!IsWindow(window))
        return;
    // Wait until the popup has started to close, because closing it can delete this object
    QTimer::singleShot(0, qApp, [window] {
        const HWND owner = win::ownerWindow(window), active = win::activeWindowOf(owner);
        const bool minimized = IsIconic(owner) || IsIconic(window);
        for (const HWND part : {owner, window}) {
            minimized ? win::restoreWindow(part) : win::showWindow(part);
            if (owner == window)
                break;
        }
        win::bringToFront(owner);
        // Some apps only accept the focus after they have been restored
        QTimer::singleShot(0, qApp, [active] { win::bringToFront(active); });
    });
}

void WindowList::close(int hwnd)
{
    if (IsWindow(OpenWindow::handleOf(hwnd)))
        win::closeWindow(OpenWindow::handleOf(hwnd));
}

int WindowList::keyboardModifiers()
{
    return QGuiApplication::queryKeyboardModifiers().toInt();
}

void WindowList::takeFocus(QWindow *window)
{
    if (window != nullptr)
        win::takeFocus(reinterpret_cast<HWND>(window->winId()));
}
