#include "app/tray.h"

#include "app/about.h"
#include "app/app_window.h"
#include "app/lifecycle.h"
#include "core/paths.h"
#include "core/settings.h"
#include "updater/update_check.h"
#include "updater/updater.h"
#include "win/shell/shell.h"
#include "win/shell/toast.h"
#include "win/window/dwm.h"

#include <QFileInfo>
#include <QImage>
#include <QPainter>

#include <shellapi.h>

namespace {

// The message the shell sends when the icon is clicked
constexpr UINT TRAY_MESSAGE = WM_APP + 1;

HICON appIcon(bool withBadge)
{
    const int size = GetSystemMetrics(SM_CXSMICON);
    QImage image = QImage(paths::appIcon()).scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (withBadge) {
        const int dot = qRound(size * 3 / 8.0);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0xEF4747));
        painter.drawEllipse(size - dot, 0, dot, dot);
    }
    return image.toHICON();
}

// A native menu with a function for every item
class Menu
{
public:
    ~Menu() { DestroyMenu(m_menu); }

    void add(const QString &label, std::function<void()> action, bool checked = false)
    {
        m_actions.push_back(std::move(action));
        AppendMenuW(m_menu, checked ? MF_CHECKED : MF_STRING, m_actions.size(), win::wide(label));
    }

    void separate() { AppendMenuW(m_menu, MF_SEPARATOR, 0, nullptr); }

    // Shows the menu at the cursor. Returns the function of the selected item after the menu has closed.
    std::function<void()> pick(HWND owner)
    {
        POINT cursor;
        GetCursorPos(&cursor);
        // The owner window has to be in the foreground, or the menu doesn't close when the user clicks elsewhere. The
        // extra message afterwards is needed to open the menu a second time, see TrackPopupMenu in the Windows
        // documentation.
        SetForegroundWindow(owner);
        const int chosen = TrackPopupMenu(m_menu, TPM_LEFTALIGN | TPM_RETURNCMD | TPM_NONOTIFY, cursor.x, cursor.y, 0,
                                          owner, nullptr);
        PostMessageW(owner, WM_NULL, 0, 0);
        return chosen > 0 ? m_actions[size_t(chosen) - 1] : std::function<void()>();
    }

private:
    HMENU m_menu = CreatePopupMenu();
    std::vector<std::function<void()>> m_actions;
};

} // namespace

Tray::Tray(QQmlEngine *engine, UpdateCheck *updates)
    : m_engine(engine)
    , m_updates(updates)
    , m_icon(appIcon(false))
    , m_taskbarCreated(RegisterWindowMessageW(L"TaskbarCreated"))
    , m_window(L"YasbTray", [this](UINT message, WPARAM, LPARAM value) -> std::optional<LRESULT> {
        if (message == TRAY_MESSAGE && value == WM_RBUTTONUP)
            showMenu();
        else if (message == m_taskbarCreated && !notify(NIM_ADD))
            // The Systray widget also sends this message to make all apps add their icons again. In that case YASB's
            // icon still exists, so it can only be modified, not added.
            notify(NIM_MODIFY);
        return std::nullopt;
    })
{
    win::allowDarkMenus(m_window.handle());
    if (!notify(NIM_ADD))
        qWarning() << "The tray icon could not be added";
    connect(updates, &UpdateCheck::found, this, &Tray::showBadge);
    connect(updates, &UpdateCheck::openRequested, this, &Tray::showUpdate);
    // This is also called when Windows starts YASB because the user clicked the notification
    win::onToast(u"update"_s, this, [updates] { updates->open(); });
}

Tray::~Tray()
{
    notify(NIM_DELETE);
    if (m_icon != nullptr)
        DestroyIcon(m_icon);
}

bool Tray::notify(DWORD action)
{
    NOTIFYICONDATAW data{.cbSize = sizeof data, .hWnd = m_window.handle(), .uID = 1};
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = TRAY_MESSAGE;
    data.hIcon = m_icon;
    wcscpy_s(data.szTip, m_updates->release() ? L"Update available" : L"YASB");
    return Shell_NotifyIconW(action, &data);
}

void Tray::showMenu()
{
    Menu menu;
    if (m_updates->release()) {
        menu.add(u"Update available"_s, [this] { m_updates->open(); });
        menu.separate();
    }
    static constexpr std::pair<const char *, const char *> programs[] = {
        {"Addons", "yasb_addons.exe"},
        {"Cloud", "yasb_cloud.exe"},
    };
    bool any = false;
    for (const auto &[label, program] : programs) {
        const QString path = paths::programDir() + u'/' + QLatin1StringView(program);
        if (QFileInfo::exists(path)) {
            menu.add(QString::fromLatin1(label), [path] { win::shellOpen(path); });
            any = true;
        }
    }
    if (any)
        menu.separate();
    menu.add(u"Config folder"_s, [] { win::shellOpen(paths::configDir()); });
    menu.add(u"Reload"_s, [] { lifecycle::restart(u"Reloading Application from tray..."_s); });
    const bool autostart = win::autostart::isEnabled();
    menu.add(
        u"Autostart"_s,
        [autostart] {
            if (autostart)
                win::autostart::disable();
            else
                win::autostart::enable(QCoreApplication::applicationFilePath());
        },
        autostart);
    menu.separate();
    menu.add(u"Documentation"_s, [] { win::shellOpen(settings::docsUrl()); });
    menu.add(u"About"_s, [this] { showAbout(); });
    menu.separate();
    menu.add(u"Exit"_s, [] { lifecycle::exit(u"Exiting Application from tray..."_s); });
    win::refreshMenuTheme();
    if (const auto action = menu.pick(m_window.handle()))
        action();
}

void Tray::showAbout()
{
    // The window owns the About object. If the window is already open, it is only activated.
    auto about = std::make_unique<About>();
    connect(about.get(), &About::updateRequested, this,
            [this](const QVariant &release) { showUpdate(release.value<updater::Release>()); });
    const QVariant value = QVariant::fromValue(about.get());
    appwindow::show(m_engine, u"Yasb.Common"_s, u"AboutWindow"_s, {{u"about"_s, value}});
    if (about->parent() != nullptr)
        about.release();
}

void Tray::showBadge()
{
    if (const HICON badged = appIcon(true)) {
        const HICON before = std::exchange(m_icon, badged);
        notify(NIM_MODIFY);
        DestroyIcon(before);
    }
}

void Tray::showUpdate(const updater::Release &release)
{
    // This object is owned by the window as well
    auto update = std::make_unique<Updater>(release, m_updates->outside(),
                                            [] { lifecycle::exit(u"Exiting Application to start installer..."_s); });
    const QVariant value = QVariant::fromValue(update.get());
    appwindow::show(m_engine, u"Yasb.Common"_s, u"UpdateWindow"_s, {{u"updater"_s, value}});
    if (update->parent() != nullptr)
        update.release();
}
