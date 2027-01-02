#include "services/windows/open_window.h"

#include "icons/icon_source.h"
#include "win/system/process.h"
#include "win/window/desktop.h"
#include "win/window/window_actions.h"

#include <QSet>

namespace {

const QString FRAME_HOST = u"ApplicationFrameHost.exe"_s;

// Parts of the Windows shell and controls that have their own window
bool isIgnoredClass(const QString &name)
{
    static const QSet<QString> classes{
        u"Progman"_s,
        u"Shell_TrayWnd"_s,
        u"Shell_SecondaryTrayWnd"_s,
        u"DV2ControlHost"_s,
        u"Windows.UI.Composition.DesktopWindowContentBridge"_s,
        u"ForegroundStaging"_s,
        u"ApplicationManager_DesktopShellWindow"_s,
        u"WorkerW"_s,
        u"Button"_s,
        u"Windows.UI.Input.InputSite.WindowClass"_s,
        u"Windows.Internal.Shell.TabProxyWindow"_s,
        u"Microsoft-Windows-Sts-ComponentHost-Elevated"_s,
        u"SysListView32"_s,
        u"XamlExplorerHostIslandWindow_WASDK"_s,
        u"Microsoft.UI.Content.PopupWindowSiteBridge"_s,
        u"Microsoft.UI.Content.DesktopChildSiteBridge"_s,
        u"SysHeader32"_s,
        u"#32768"_s,
        u"msctls_statusbar32"_s,
        u"DirectUIHWND"_s,
        u"SHELLDLL_DefView"_s,
    };
    return classes.contains(name);
}

// For example Start or Search
bool isShellSurface(const OpenWindow &window, LONG style)
{
    static const QSet<QString> frames{u"ApplicationFrameWindow"_s, u"Windows.UI.Core.CoreWindow"_s,
                                      u"StartMenuSizingFrame"_s, u"Shell_LightDismissOverlay"_s};
    static const QSet<QString> ofExplorer{u"ImmersiveBackgroundWindow"_s, u"SearchPane"_s, u"NativeHWNDHost"_s,
                                          u"Shell_CharmWindow"_s, u"ImmersiveLauncher"_s};
    if (frames.contains(window.className))
        return (style & WS_EX_WINDOWEDGE) == 0;
    // Other programs can also have windows with these class names
    return ofExplorer.contains(window.className)
           && window.process().compare(u"explorer.exe"_s, Qt::CaseInsensitive) == 0;
}

} // namespace

OpenWindow OpenWindow::read(HWND window)
{
    OpenWindow open;
    open.handle = window;
    open.minimized = IsIconic(window);
    open.refresh();
    return open;
}

void OpenWindow::refresh()
{
    title = win::windowTitle(handle);
    className = win::className(handle);
    monitor = MonitorFromWindow(handle, MONITOR_DEFAULTTONEAREST);
    canMinimize = win::canMinimize(handle);
    cloaked = win::isCloaked(handle);
    const DWORD owner = win::windowProcess(handle);
    if (owner != processId || program.isEmpty()) {
        processId = owner;
        program = win::processPath(owner);
    }
}

QString OpenWindow::process() const
{
    return program.sliced(program.lastIndexOf(u'\\') + 1);
}

bool OpenWindow::isUwpApp() const
{
    return className == u"Windows.UI.Core.CoreWindow"_s || className == u"ApplicationFrameWindow"_s
           || process() == FRAME_HOST;
}

bool OpenWindow::canBePrelaunched() const
{
    return cloaked && process() == FRAME_HOST;
}

bool OpenWindow::belongsOnTaskbar() const
{
    if (GetAncestor(handle, GA_ROOT) != handle || !IsWindowVisible(handle) || title.trimmed().isEmpty())
        return false;
    const LONG style = GetWindowLongW(handle, GWL_EXSTYLE);
    if ((style & WS_EX_TOOLWINDOW) != 0)
        return false;
    if ((style & WS_EX_APPWINDOW) == 0 && ((style & WS_EX_NOACTIVATE) != 0 || GetWindow(handle, GW_OWNER) != nullptr))
        return false;
    // The app has removed the window from the taskbar with ITaskbarList::DeleteTab
    if (GetPropW(handle, L"ITaskList_Deleted") != nullptr)
        return false;
    return !isShellSurface(*this, style) && process() != u"SearchHost.exe"_s && !isIgnoredClass(className);
}

QVariantMap OpenWindow::toMap(int iconRevision) const
{
    return {{u"hwnd"_s, number()},
            {u"appId"_s, appId},
            {u"title"_s, title},
            {u"icon"_s, IconSource::window(quint64(handle)).url(iconRevision)},
            {u"process"_s, process()},
            {u"className"_s, className},
            {u"active"_s, active},
            {u"flashing"_s, flashing},
            {u"minimized"_s, minimized},
            {u"cloaked"_s, cloaked},
            {u"canMinimize"_s, canMinimize}};
}
