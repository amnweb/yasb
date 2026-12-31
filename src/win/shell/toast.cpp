#include "win/shell/toast.h"

#include "core/paths.h"
#include "core/settings.h"
#include "win/text.h"
#include "win/windows.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>

#include <notificationactivationcallback.h>

#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.UI.Notifications.h>

namespace {

// The app identity that Windows uses for the notifications. It depends on how YASB was installed.
QString appIdentity()
{
    static const QString identity = [] {
        const QString id = QString::fromLatin1(settings::APP_ID);
        if (win::isAppRegistered())
            return id;
        // Scoop doesn't create this key, but it creates a shortcut, and Windows uses its name and icon
        const QString shortcut = qEnvironmentVariable("APPDATA")
                                 + u"/Microsoft/Windows/Start Menu/Programs/Scoop Apps/YASB.lnk"_s;
        if (QFileInfo::exists(shortcut))
            return QDir::toNativeSeparators(paths::programDir() + u"/yasb.exe"_s);
        return QString::fromLatin1(settings::APP_NAME);
    }();
    return identity;
}

QHash<QString, std::function<void()>> &actions()
{
    static QHash<QString, std::function<void()>> all;
    return all;
}

// Receives clicks on notifications of YASB. The class is registered by the installer.
struct Activator : winrt::implements<Activator, INotificationActivationCallback>
{
    HRESULT STDMETHODCALLTYPE Activate(LPCWSTR, LPCWSTR action, const NOTIFICATION_USER_INPUT_DATA *,
                                       ULONG) noexcept override
    {
        // Use a copy, because the handler can change the list of actions
        if (const auto handler = actions().value(QString::fromWCharArray(action)))
            handler();
        return S_OK;
    }
};

struct ActivatorFactory : winrt::implements<ActivatorFactory, IClassFactory>
{
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown *outer, REFIID id, void **result) noexcept override
    {
        *result = nullptr;
        if (outer != nullptr)
            return CLASS_E_NOAGGREGATION;
        return winrt::make<Activator>()->QueryInterface(id, result);
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) noexcept override { return S_OK; }
};

QUuid &activator()
{
    static QUuid id = QUuid::fromString(QLatin1StringView(settings::TOAST_ACTIVATOR));
    return id;
}

// Must run on the GUI thread, because the clicks arrive through its message loop
void takeClicks()
{
    static DWORD registration = 0;
    if (registration != 0)
        return;
    const HRESULT result = CoRegisterClassObject(GUID(activator()), winrt::make<ActivatorFactory>().get(),
                                                 CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE, &registration);
    if (FAILED(result)) {
        qWarning().noquote() << "Clicks on YASB's notifications can't reach it:" << win::errorText(DWORD(result));
        return;
    }
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, [] { CoRevokeClassObject(std::exchange(registration, 0)); });
}

} // namespace

bool win::isAppRegistered()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                      wide(u"SOFTWARE\\Classes\\AppUserModelId\\"_s + QLatin1StringView(settings::APP_ID)), 0, KEY_READ,
                      &key)
        != ERROR_SUCCESS)
        return false;
    RegCloseKey(key);
    return true;
}

void win::showToast(const Toast &toast)
{
    using namespace winrt::Windows::UI::Notifications;
    // For protocol, Windows opens the link itself
    const QString kind = toast.action.isEmpty() ? u"protocol"_s : u"foreground"_s;
    const QString target = (toast.action.isEmpty() ? toast.link.toString(QUrl::FullyEncoded) : toast.action)
                               .toHtmlEscaped();
    const QString launch = target.isEmpty() ? QString() : u" launch=\"%1\""_s.arg(target);
    const QString button = toast.button.isEmpty()
                               ? QString()
                               : u"<actions><action content=\"%1\" activationType=\"%2\" arguments=\"%3\"/></actions>"_s
                                     .arg(toast.button.toHtmlEscaped(), kind, target);
    const QString xml = uR"(<toast activationType="%1"%2 duration="short"><visual><binding template="ToastGeneric">
<image placement="appLogoOverride" hint-crop="circle" src="%3"/><text>%4</text><text>%5</text>
</binding></visual>%6</toast>)"_s.arg(kind, launch,
                                      QDir::toNativeSeparators(paths::appIconTransparent()).toHtmlEscaped(),
                                      toast.title.toHtmlEscaped(), toast.message.toHtmlEscaped(), button);
    try {
        winrt::Windows::Data::Xml::Dom::XmlDocument document;
        document.LoadXml(wide(xml));
        ToastNotificationManager::CreateToastNotifier(wide(appIdentity())).Show(ToastNotification(document));
    } catch (const winrt::hresult_error &error) {
        qWarning().noquote() << u"Could not show the notification '%1': %2"_s.arg(toast.title,
                                                                                  win::text(error.message()));
    }
}

void win::setToastActivator(const QUuid &id)
{
    activator() = id;
}

void win::onToast(const QString &action, QObject *owner, std::function<void()> handler)
{
    takeClicks();
    actions().insert(action, std::move(handler));
    QObject::connect(owner, &QObject::destroyed, [action] { actions().remove(action); });
}
