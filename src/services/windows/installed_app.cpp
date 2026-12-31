#include "services/windows/installed_app.h"

#include "win/system/process.h"
#include "win/text.h"
#include "win/window/desktop.h"
#include "win/window/window_actions.h"

#include <QFileInfo>
#include <QSet>

#include <shobjidl_core.h>

#include <propkey.h>
#include <winrt/base.h>

namespace {

// Returns the processes of this program and all processes started by them
QSet<DWORD> processTree(const QString &program)
{
    const QList<win::RunningProcess> processes = win::runningProcesses();
    QSet<DWORD> tree;
    for (const win::RunningProcess &process : processes) {
        if (process.program.compare(program, Qt::CaseInsensitive) == 0)
            tree.insert(process.id);
    }
    for (qsizetype before = 0; before != tree.size();) {
        before = tree.size();
        for (const win::RunningProcess &process : processes) {
            if (tree.contains(process.parent))
                tree.insert(process.id);
        }
    }
    return tree;
}

HWND windowOf(const QString &id, const QString &program)
{
    QList<HWND> windows = win::topLevelWindows();
    // A minimized UWP app also has a hidden window of this class, which must not be restored
    windows.removeIf([](HWND window) {
        return !IsWindowVisible(window) || win::className(window) == u"Windows.UI.Core.CoreWindow"_s;
    });
    for (const HWND window : std::as_const(windows)) {
        if (win::windowAppId(window) == id)
            return window;
    }
    if (program.isEmpty())
        return nullptr;
    const QSet<DWORD> processes = processTree(program);
    for (const HWND window : std::as_const(windows)) {
        if (processes.contains(win::windowProcess(window)) && GetWindowTextLengthW(window) > 0)
            return window;
    }
    return nullptr;
}

} // namespace

ShellApp::ShellApp(const QString &id)
{
    winrt::com_ptr<IShellItem2> item;
    if (FAILED(SHCreateItemFromParsingName(win::wide(u"shell:AppsFolder\\"_s + id), nullptr, IID_PPV_ARGS(item.put()))))
        return;
    wchar_t *text = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &text)))
        name = win::takeText(text).trimmed();
    if (SUCCEEDED(item->GetString(PKEY_Link_TargetParsingPath, &text)))
        program = QFileInfo(win::takeText(text)).fileName();
}

bool isProgramId(const QString &id)
{
    return id.endsWith(u".exe"_s, Qt::CaseInsensitive);
}

DWORD processOfApp(const QString &id)
{
    for (const win::RunningProcess &process : win::runningProcesses()) {
        if (win::processAppId(process.id) == id)
            return process.id;
    }
    // Some apps only set the ID for their windows
    for (const HWND window : win::topLevelWindows()) {
        if (IsWindowVisible(window) && win::windowAppId(window).compare(id, Qt::CaseInsensitive) == 0)
            return win::windowProcess(window);
    }
    return 0;
}

QString appProgram(DWORD process)
{
    const QString program = QFileInfo(win::processPath(process)).fileName();
    return program.compare(u"pwahelper.exe"_s, Qt::CaseInsensitive) == 0 ? u"msedge.exe"_s : program;
}

QString programOfApp(const QString &id)
{
    if (isProgramId(id))
        return QFileInfo(id).fileName();
    const QString program = appProgram(processOfApp(id));
    return program.isEmpty() ? ShellApp(id).program : program;
}

bool showAppWindow(const QString &id, const QString &program)
{
    const HWND window = windowOf(id, program);
    if (window == nullptr)
        return false;
    if (IsIconic(window))
        win::restoreWindow(window);
    win::bringToFront(window);
    return true;
}
