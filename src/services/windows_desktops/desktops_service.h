#pragma once

#include "win/shell/virtual_desktops.h"

#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>

class QThread;
class DesktopsWorker;

// The virtual desktops, shared by all widgets. Explorer is called on a separate thread, and results are sent as
// signals. Tests provide their own desktops.
class DesktopsService : public QObject
{
    Q_OBJECT

public:
    struct State
    {
        QList<win::VirtualDesktop> desktops;
        // The number of the current desktop, starting at 1. 0 if Explorer hasn't responded yet.
        int current = 0;

        bool operator==(const State &) const = default;
    };

    // The active window. pinned is empty for a window that isn't shown in Alt+Tab.
    struct Front
    {
        HWND window = nullptr;
        std::optional<win::Pinned> pinned;

        bool operator==(const Front &) const = default;
    };

    using Connect = std::function<std::unique_ptr<win::VirtualDesktops>(std::function<void()> changed)>;
    using WindowInFront = std::function<HWND()>;

    static std::shared_ptr<DesktopsService> shared();
    explicit DesktopsService(Connect connect = win::VirtualDesktops::connect, WindowInFront windowInFront = {});
    ~DesktopsService() override;

    const State &state() const { return m_state; }
    // The last active window. YASB, the desktop and the taskbar are ignored.
    const Front &front() const { return m_front; }
    // Returns null if one of those is active
    HWND windowInFront() const { return m_windowInFront(); }
    // Checks again whether the active window is pinned
    void readFront();

    // Changes the desktops and then reads them again. what is used in the log, for example "create a desktop".
    void request(const QString &what, std::function<void(win::VirtualDesktops &)> work);

Q_SIGNALS:
    void changed();
    void frontChanged();

private:
    WindowInFront m_windowInFront;
    QTimer m_check;
    QThread *m_thread;
    // Lives on the desktops thread
    DesktopsWorker *m_worker;
    State m_state;
    Front m_front;
};
