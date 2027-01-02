#include "services/notifications/notification_service.h"

#include "core/background.h"
#include "services/notifications/toast_activation.h"
#include "services/notifications/toast_images.h"
#include "win/events/wnf.h"
#include "win/text.h"

#include <QCoreApplication>
#include <QOperatingSystemVersion>
#include <QTimer>

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.Management.h>
#include <winrt/Windows.UI.Notifications.h>

namespace {

using namespace std::chrono_literals;
using winrt::Windows::UI::Notifications::KnownNotificationBindings;
using winrt::Windows::UI::Notifications::NotificationKinds;
using winrt::Windows::UI::Notifications::ToastNotification;
using winrt::Windows::UI::Notifications::ToastNotificationManager;
using winrt::Windows::UI::Notifications::UserNotification;
using winrt::Windows::UI::Notifications::Management::UserNotificationListener;
using winrt::Windows::UI::Notifications::Management::UserNotificationListenerAccessStatus;

// Combines several changes into one update
constexpr auto REFRESH_DELAY = 100ms;

NotificationApp appOf(const UserNotification &notification)
{
    try {
        const auto app = notification.AppInfo();
        return {win::text(app.AppUserModelId()), win::text(app.DisplayInfo().DisplayName()),
                win::text(app.PackageFamilyName())};
    } catch (const winrt::hresult_error &) {
        // The sender hasn't registered an ID
        return {};
    }
}

QStringList textsOf(const UserNotification &notification)
{
    QStringList texts;
    try {
        const auto binding = notification.Notification().Visual().GetBinding(KnownNotificationBindings::ToastGeneric());
        if (binding == nullptr)
            return {};
        for (const auto &element : binding.GetTextElements()) {
            // Windows returns a space for an empty text
            if (const QString line = win::text(element.Text()).trimmed(); !line.isEmpty())
                texts.append(line);
        }
    } catch (...) {
        background::caught(u"Could not read the text of notification %1"_s.arg(notification.Id()));
    }
    return texts;
}

QList<ToastContent> historyOf(const QString &appId, qsizetype count)
{
    QList<ToastContent> contents;
    try {
        for (const ToastNotification &toast : ToastNotificationManager::History().GetHistory(win::wide(appId))) {
            if (contents.size() >= count)
                break;
            try {
                if (const auto content = ToastContent::parse(win::text(toast.Content().GetXml())))
                    contents.append(*content);
            } catch (const winrt::hresult_error &) {
                // Windows keeps up to 100 notifications per app, but only the latest 20 still have their content
            }
        }
    } catch (...) {
        background::caught(u"Could not read the notifications of %1"_s.arg(appId));
    }
    return contents;
}

// Reads the notifications from Windows. It must only be used by one thread.
class Listener
{
public:
    // Returns nothing if the user doesn't allow the access
    std::optional<QList<Notification>> read()
    {
        if (!m_listener) {
            m_listener = UserNotificationListener::Current();
            if (m_listener.RequestAccessAsync().get() != UserNotificationListenerAccessStatus::Allowed)
                qWarning() << "The access to notifications is turned off in Windows, so their list stays empty";
        }
        m_notifications.clear();
        if (m_listener.GetAccessStatus() != UserNotificationListenerAccessStatus::Allowed)
            return std::nullopt;
        QHash<quint32, NotificationApp> apps;
        for (const UserNotification &listed : m_listener.GetNotificationsAsync(NotificationKinds::Toast).get()) {
            const quint32 id = listed.Id();
            // Cached, because this is slow and never changes
            const auto known = m_apps.constFind(id);
            apps[id] = known != m_apps.cend() ? *known : appOf(listed);
            const auto time = std::chrono::floor<std::chrono::milliseconds>(
                winrt::clock::to_sys(listed.CreationTime()));
            m_notifications.append(
                {.id = id, .app = apps[id], .time = time.time_since_epoch().count(), .texts = textsOf(listed)});
        }
        m_apps = apps;
        std::ranges::stable_sort(m_notifications, std::greater(), &Notification::time);
        addContents(m_notifications, historyOf, [](const QString &source, const NotificationApp &app) {
            return ToastImages::ofApp(app.id, app.family).file(source);
        });
        return m_notifications;
    }

    void clearAll()
    {
        QSet<QString> apps;
        for (const Notification &notification : std::as_const(m_notifications))
            apps.insert(notification.app.id);
        apps.remove(QString());
        // Windows can only remove all notifications at once for packaged apps
        for (const QString &app : std::as_const(apps))
            clearHistory(app);
        if (m_listener) {
            for (const UserNotification &left : m_listener.GetNotificationsAsync(NotificationKinds::Toast).get())
                remove(left.Id());
        }
    }

    void clearApp(const QString &appId)
    {
        if (!appId.isEmpty())
            return clearHistory(appId);
        for (const Notification &notification : std::as_const(m_notifications)) {
            if (notification.app.id.isEmpty())
                remove(notification.id);
        }
    }

    void remove(quint32 id)
    {
        if (!m_listener)
            return;
        try {
            m_listener.RemoveNotification(id);
        } catch (...) {
            background::caught(u"Could not remove notification %1"_s.arg(id));
        }
    }

private:
    static void clearHistory(const QString &appId)
    {
        try {
            ToastNotificationManager::History().Clear(win::wide(appId));
        } catch (...) {
            background::caught(u"Could not clear the notifications of %1"_s.arg(appId));
        }
    }

    UserNotificationListener m_listener{nullptr};
    QHash<quint32, NotificationApp> m_apps;
    QList<Notification> m_notifications;
};

class WindowsNotifications : public NotificationService
{
public:
    explicit WindowsNotifications(QObject *parent)
        : NotificationService(parent)
        , m_countState(QOperatingSystemVersion::current() >= QOperatingSystemVersion::Windows11
                           ? win::wnf::NOTIFICATION_TOTAL
                           : win::wnf::NOTIFICATIONS_UNREAD)
    {
        m_refresh.setSingleShot(true);
        m_refresh.setInterval(REFRESH_DELAY);
        connect(&m_refresh, &QTimer::timeout, this, [this] { read(); });
        win::wnf::subscribe(m_countState, [owner = QPointer(this)] {
            background::post([owner] {
                if (owner)
                    owner->changed();
            });
        });
    }

    void refresh() override
    {
        if (!m_refresh.isActive())
            m_refresh.start();
    }

    void clearAll() override
    {
        change([](Listener &listener) { listener.clearAll(); });
    }
    void clearApp(const QString &appId) override
    {
        change([appId](Listener &listener) { listener.clearApp(appId); });
    }
    void remove(quint32 id) override
    {
        change([id](Listener &listener) { listener.remove(id); });
    }

    void open(const Notification &notification) override
    {
        // Don't use the worker thread, because the app can take a long time to respond
        background::run(
            this, [notification] { return openNotification(notification); },
            [this, id = notification.id](bool opened, const QString &) {
                if (opened)
                    remove(id);
            },
            u"Could not open a notification"_s);
    }

private:
    void changed()
    {
        setCount(int(win::wnf::read(m_countState).value_or(0)));
        refresh();
    }

    void read()
    {
        m_worker.submit([listener = m_listener, owner = QPointer(this)] {
            std::optional<QList<Notification>> list = QList<Notification>();
            try {
                list = listener->read();
            } catch (...) {
                background::caught(u"Could not read the notifications"_s);
            }
            background::post([owner, list] {
                if (owner)
                    owner->setNotifications(list.value_or(QList<Notification>()), list.has_value());
            });
        });
    }

    template<typename Change>
    void change(Change change)
    {
        m_worker.submit([listener = m_listener, owner = QPointer(this), change] {
            change(*listener);
            background::post([owner] {
                if (owner)
                    owner->refresh();
            });
        });
    }

    quint64 m_countState;
    QTimer m_refresh;
    std::shared_ptr<Listener> m_listener = std::make_shared<Listener>();
    background::Worker m_worker;
};

} // namespace

NotificationService &NotificationService::instance()
{
    static auto *service = new WindowsNotifications(QCoreApplication::instance());
    return *service;
}

void NotificationService::setCount(int count)
{
    if (std::exchange(m_count, count) != count)
        emit countChanged();
}

void NotificationService::setNotifications(const QList<Notification> &notifications, bool allowed)
{
    m_notifications = notifications;
    m_allowed = allowed;
    emit notificationsChanged();
}
