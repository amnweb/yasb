#pragma once

#include "win/windows.h"

#include <QList>
#include <QString>
#include <QUuid>

#include <functional>
#include <memory>
#include <optional>

namespace win {

struct VirtualDesktop
{
    QUuid id;
    // Empty if the user hasn't renamed the desktop
    QString name;
    // Windows that are pinned to all desktops don't count
    bool hasWindows = false;

    bool operator==(const VirtualDesktop &) const = default;
};

// Whether a window or its app is pinned to all desktops
struct Pinned
{
    bool window = false;
    bool app = false;

    bool operator==(const Pinned &) const = default;
};

// The virtual desktops of Explorer. All functions block, so don't use them on the GUI thread. All functions except
// listen throw winrt::hresult_error if Explorer doesn't respond or the call fails.
class VirtualDesktops
{
public:
    // Must be called on a thread with an event loop in a single-threaded COM apartment, and the object must stay on
    // this thread. changed is called there. Also throws if YASB doesn't support this version of Windows.
    static std::unique_ptr<VirtualDesktops> connect(std::function<void()> changed);
    static bool canSetWallpaper();

    VirtualDesktops() = default;
    virtual ~VirtualDesktops() = default;
    Q_DISABLE_COPY_MOVE(VirtualDesktops)

    // Registers for changes in Explorer. Returns false if Explorer rejects it, and can then be called again.
    virtual bool listen() = 0;

    // The first build of Windows with the interfaces in use, for bug reports. 0 for Windows 10.
    virtual int interfaces() const = 0;

    // Sorted like in Task View
    virtual QList<VirtualDesktop> all() = 0;
    virtual QUuid current() = 0;
    // Returns nothing if the window isn't shown in Alt+Tab
    virtual std::optional<Pinned> pinned(HWND window) = 0;

    virtual void switchTo(const QUuid &desktop) = 0;
    virtual QUuid create() = 0;
    // The windows are moved to the desktop other
    virtual void remove(const QUuid &desktop, const QUuid &other) = 0;
    virtual void rename(const QUuid &desktop, const QString &name) = 0;
    virtual void setWallpaper(const QUuid &desktop, const QString &path) = 0;
    virtual void setWallpaperOfAll(const QString &path) = 0;
    virtual void move(HWND window, const QUuid &desktop) = 0;
    virtual void pinWindow(HWND window, bool pin) = 0;
    virtual void pinApp(HWND window, bool pin) = 0;
};

} // namespace win
