#include "win/system/fonts.h"

#include "win/events/window_messages.h"

#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QSet>
#include <QSettings>
#include <QTimer>

namespace {

QSet<QString> installedFonts()
{
    const QDir folder(qEnvironmentVariable("WINDIR") + u"/Fonts"_s);
    QSet<QString> files;
    for (const QString &root : {u"HKEY_CURRENT_USER"_s, u"HKEY_LOCAL_MACHINE"_s}) {
        const QSettings fonts(root + uR"(\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts)"_s,
                              QSettings::NativeFormat);
        // Fonts for all users are stored as file names, and fonts of a user as full paths
        for (const QString &name : fonts.allKeys())
            files.insert(
                QDir::cleanPath(folder.absoluteFilePath(QDir::fromNativeSeparators(fonts.value(name).toString()))));
    }
    return files;
}

} // namespace

void win::followInstalledFonts(QObject *owner)
{
    auto *read = new QTimer(owner);
    read->setSingleShot(true);
    read->setInterval(100);
    read->callOnTimeout(owner, [known = installedFonts()]() mutable {
        const QSet<QString> fonts = installedFonts();
        bool loaded = false;
        for (const QString &path : fonts - known) {
            if (QFontDatabase::addApplicationFont(path) == -1)
                qWarning().noquote() << "Could not load the installed font" << path;
            else
                loaded = true;
        }
        known = fonts;
        if (loaded) {
            for (QWindow *window : QGuiApplication::topLevelWindows()) {
                if (auto *quick = qobject_cast<QQuickWindow *>(window))
                    quick->update();
            }
        }
    });
    // All windows of YASB receive this message, so read the fonts once after the last one
    onMessage(WM_FONTCHANGE, owner, [read](HWND, WPARAM, LPARAM) -> std::optional<LRESULT> {
        read->start();
        return std::nullopt;
    });
}
