#include "services/notifications/toast_activation.h"

#include "services/notifications/toast_images.h"
#include "services/windows/installed_app.h"
#include "services/windows/start_menu.h"
#include "win/shell/shell.h"

#include <QDebug>
#include <QFile>
#include <QRegularExpression>
#include <QSettings>
#include <QXmlStreamReader>

#include <notificationactivationcallback.h>
#include <winrt/base.h>

namespace {

bool callActivator(const QString &appId, const QString &launch)
{
    const QUuid activator = appId.isEmpty() ? QUuid() : activatorOf(appId);
    if (activator.isNull())
        return false;
    // Only use a separate process, so that no code of the app runs in YASB
    winrt::com_ptr<INotificationActivationCallback> callback;
    HRESULT result = CoCreateInstance(activator, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(callback.put()));
    if (SUCCEEDED(result)) {
        AllowSetForegroundWindow(ASFW_ANY);
        result = callback->Activate(win::wide(appId), win::wide(launch), nullptr, 0);
    }
    if (FAILED(result))
        qWarning().noquote() << appId << "did not take the click on its notification -" << win::errorText(result);
    return SUCCEEDED(result);
}

bool showApp(const QString &appId)
{
    if (appId.isEmpty())
        return false;
    if (showAppWindow(appId, programOfApp(appId)))
        return true;
    if (ShellApp(appId).name.isEmpty())
        return false;
    win::shellOpen(u"shell:AppsFolder\\"_s + appId);
    return true;
}

} // namespace

bool openNotification(const Notification &notification)
{
    const ToastContent &content = notification.content;
    bool opened = false;
    if (content.activation == "protocol"_L1 && isLink(content.launch)) {
        AllowSetForegroundWindow(ASFW_ANY);
        win::shellOpen(content.launch);
        opened = true;
    } else if (content.activation == "foreground"_L1 || content.activation == "background"_L1) {
        opened = callActivator(notification.app.id, content.launch);
    }
    // If the notification has no launch arguments, the app doesn't know which one was clicked, so activate its window
    // as well
    if (!opened || content.launch.isEmpty())
        opened = showApp(notification.app.id) || opened;
    return opened;
}

bool isLink(const QString &launch)
{
    // A scheme has at least two letters. A single letter is a drive.
    static const QRegularExpression scheme(u"^[A-Za-z][A-Za-z0-9+.-]+:"_s);
    return scheme.match(launch).hasMatch() && !launch.startsWith("file:"_L1, Qt::CaseInsensitive);
}

QUuid activatorOf(const QString &appId)
{
    const QSettings registration(u"HKEY_CLASSES_ROOT\\AppUserModelId\\"_s + appId, QSettings::NativeFormat);
    const QUuid registered(registration.value("CustomActivator"_L1).toString());
    if (!registered.isNull())
        return registered;
    const StartMenu startMenu;
    if (const StartMenu::Entry *entry = startMenu.withAppId(appId); entry && !entry->shortcut.toastActivator.isNull())
        return entry->shortcut.toastActivator;
    const QString app = appId.section(u'!', 1);
    return app.isEmpty() ? QUuid() : manifestActivator(packageFolder(appId), app);
}

QUuid manifestActivator(const QString &folder, const QString &app)
{
    QFile file(folder + u"/AppxManifest.xml"_s);
    if (folder.isEmpty() || app.isEmpty() || !file.open(QIODevice::ReadOnly))
        return {};
    QXmlStreamReader xml(&file);
    bool isApp = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        if (xml.name() == "Application"_L1)
            isApp = xml.attributes().value("Id"_L1) == app;
        else if (isApp && xml.name() == "ToastNotificationActivation"_L1)
            return QUuid(xml.attributes().value("ToastActivatorCLSID"_L1));
    }
    return {};
}
