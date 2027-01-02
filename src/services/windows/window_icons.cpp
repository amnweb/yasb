#include "services/windows/window_icons.h"

#include "icons/icon_service.h"
#include "win/window/desktop.h"

#include <QSet>

QVariantList windowIcons(const QList<WorkspaceWindow> &windows, const QVariantMap &options)
{
    const bool hideFloating = options[u"hideFloating"_s].toBool();
    const bool hideDuplicates = options[u"hideDuplicates"_s].toBool();
    const int most = options[u"maxIcons"_s].toInt();
    const int revision = IconService::instance().revision();
    QVariantList icons;
    QSet<DWORD> processes;
    for (const WorkspaceWindow &window : windows) {
        if (window.handle == 0 || (hideFloating && window.floating))
            continue;
        if (hideDuplicates) {
            // 0 if the window no longer exists
            const DWORD process = win::processId(reinterpret_cast<HWND>(window.handle));
            if (process != 0 && processes.contains(process))
                continue;
            processes.insert(process);
        }
        icons.append(QVariantMap{{u"hwnd"_s, int(window.handle)},
                                 {u"title"_s, window.title},
                                 {u"source"_s, IconSource::window(quint64(window.handle)).url(revision)}});
        if (most > 0 && icons.size() >= most)
            break;
    }
    return icons;
}
