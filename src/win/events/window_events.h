#pragma once

#include "win/windows.h"

#include <QHash>
#include <QObject>

namespace win {

// Receives events about top-level windows of other apps, for example EVENT_OBJECT_CLOAKED
class WindowEvents : public QObject
{
    Q_OBJECT

public:
    static WindowEvents *instance();
    ~WindowEvents() override;

    // Also emits triggered() for this event from now on
    void follow(DWORD event);

Q_SIGNALS:
    void triggered(DWORD event, HWND window);

private:
    explicit WindowEvents(QObject *parent);

    QHash<DWORD, HWINEVENTHOOK> m_hooks;
};

} // namespace win
