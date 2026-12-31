#include "win/events/window_events.h"

#include <QCoreApplication>
#include <QDebug>

namespace {
win::WindowEvents *current = nullptr;

void CALLBACK received(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD)
{
    // Ignore events for objects inside a window
    if (current == nullptr || window == nullptr || object != OBJID_WINDOW || child != CHILDID_SELF)
        return;
    // Ignore child windows such as buttons. Windows that no longer exist have no root.
    const HWND root = GetAncestor(window, GA_ROOT);
    if (root == nullptr || root == window)
        emit current->triggered(event, window);
}
} // namespace

win::WindowEvents *win::WindowEvents::instance()
{
    if (current == nullptr)
        current = new WindowEvents(QCoreApplication::instance());
    return current;
}

win::WindowEvents::WindowEvents(QObject *parent)
    : QObject(parent)
{
}

win::WindowEvents::~WindowEvents()
{
    current = nullptr;
    for (const HWINEVENTHOOK hook : std::as_const(m_hooks))
        UnhookWinEvent(hook);
}

void win::WindowEvents::follow(DWORD event)
{
    if (m_hooks.contains(event))
        return;
    const HWINEVENTHOOK hook = SetWinEventHook(event, event, nullptr, received, 0, 0,
                                               WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    if (hook == nullptr)
        qCritical() << "SetWinEventHook failed for event" << event;
    else
        m_hooks.insert(event, hook);
}
