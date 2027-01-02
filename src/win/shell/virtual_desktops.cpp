#include "win/shell/virtual_desktops.h"

#include "win/shell/virtual_desktop_interfaces.h"
#include "win/window/desktop.h"

#include <QDebug>

#include <objectarray.h>
#include <servprov.h>
#include <winstring.h>

#include <winrt/base.h>

#include <atomic>

using namespace win::explorer;
using winrt::check_hresult;
using Object = winrt::com_ptr<IUnknown>;

namespace {

// Called by Explorer on the thread that created the connection, also while this thread is waiting for a call to
// Explorer
class Listener final : public Notification10, public Notification21H2, public Notification23H2, public ViewNotification
{
public:
    Listener(const IID &notification, std::function<void()> changed)
        : m_notification(notification)
        , m_changed(std::move(changed))
    {
    }

    // Explorer can keep a reference to this object after it was unregistered
    void stop() { m_changed = nullptr; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **object) override
    {
        if (id == VIEW_NOTIFICATION)
            *object = static_cast<ViewNotification *>(this);
        else if (id == NOTIFICATION_NAMES || id == __uuidof(IUnknown))
            *object = static_cast<Notification10 *>(this);
        else if (id == m_notification)
            *object = notification();
        else
            *object = nullptr;
        if (*object == nullptr)
            return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_references; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG left = --m_references;
        if (left == 0)
            delete this;
        return left;
    }

    // For Windows 10, 22H2 and later
    HRESULT STDMETHODCALLTYPE created(void *) override { return tell(); }
    HRESULT STDMETHODCALLTYPE destroyBegins(void *, void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE destroyFailed(void *, void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE destroyed(void *, void *) override { return tell(); }
    HRESULT STDMETHODCALLTYPE moved(void *, void *, void *) override { return tell(); }
    HRESULT STDMETHODCALLTYPE currentChanged(void *, void *) override { return tell(); }
    HRESULT STDMETHODCALLTYPE switched(void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE remoteConnected(void *) override { return S_OK; }
    // For 21H2
    HRESULT STDMETHODCALLTYPE created(void *, void *) override { return tell(); }
    HRESULT STDMETHODCALLTYPE destroyBegins(void *, void *, void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE destroyFailed(void *, void *, void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE destroyed(void *, void *, void *) override { return tell(); }
    HRESULT STDMETHODCALLTYPE unknown(void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE moved(void *, void *, void *, void *) override { return tell(); }
    HRESULT STDMETHODCALLTYPE currentChanged(void *, void *, void *) override { return tell(); }
    // The same for all versions
    HRESULT STDMETHODCALLTYPE viewChanged(void *) override { return tell(); }
    HRESULT STDMETHODCALLTYPE renamed(void *, void *) override { return tell(); }
    HRESULT STDMETHODCALLTYPE wallpaperChanged(void *, void *) override { return S_OK; }

    HRESULT STDMETHODCALLTYPE viewListChanged(void *, UINT change, void *) override
    {
        return std::ranges::find(VIEW_CHANGES, change) != VIEW_CHANGES.end() ? tell() : S_OK;
    }

    // Returns the interface for this version of Windows
    IUnknown *notification()
    {
        if (m_notification == NOTIFICATION_10)
            return static_cast<Notification10 *>(this);
        if (m_notification == NOTIFICATION_21H2)
            return static_cast<Notification21H2 *>(this);
        return static_cast<Notification23H2 *>(this);
    }

private:
    ~Listener() = default;

    HRESULT tell()
    {
        if (m_changed)
            m_changed();
        return S_OK;
    }

    std::atomic<ULONG> m_references = 1;
    const IID m_notification;
    std::function<void()> m_changed;
};

struct ReleaseListener
{
    void operator()(Listener *listener) const
    {
        listener->stop();
        listener->Release();
    }
};

Object query(IServiceProvider *provider, const GUID &service, const IID &id)
{
    Object object;
    check_hresult(provider->QueryService(service, id, object.put_void()));
    return object;
}

QString take(HSTRING text)
{
    UINT32 size = 0;
    const wchar_t *letters = WindowsGetStringRawBuffer(text, &size);
    const QString copy = QString::fromWCharArray(letters, qsizetype(size));
    WindowsDeleteString(text);
    return copy;
}

HSTRING textOf(const winrt::hstring &text)
{
    return static_cast<HSTRING>(winrt::get_abi(text));
}

winrt::hstring toHstring(const QString &text)
{
    return winrt::hstring(std::wstring_view(win::wide(text), size_t(text.size())));
}

class ExplorerDesktops final : public win::VirtualDesktops
{
public:
    explicit ExplorerDesktops(std::function<void()> changed)
        : m_provider(winrt::create_instance<IServiceProvider>(IMMERSIVE_SHELL, CLSCTX_LOCAL_SERVER))
        , m_layout(findLayout())
        , m_views(query(m_provider.get(), views::IID_VIEWS, views::IID_VIEWS))
        , m_pinned(query(m_provider.get(), PINNED_APPS, pinned::IID_PINNED))
        , m_listener(new Listener(m_layout->notification, std::move(changed)))
    {
        // Early versions of Windows 10 without desktop names don't have this manager
        if (m_layout->setName == 0 && win::build() >= names::FIRST_BUILD
            && FAILED(m_provider->QueryService(MANAGER, names::IID_MANAGER, m_namesManager.put_void())))
            qInfo() << "Virtual desktops can't be renamed in this version of Windows";
    }

    ~ExplorerDesktops() override
    {
        m_listener->stop();
        if (m_viewsCookie)
            call(m_views.get(), views::STOP_LISTENING, *m_viewsCookie);
        if (m_cookie)
            call(m_notifications.get(), notifications::STOP_LISTENING, *m_cookie);
    }

    bool listen() override
    {
        if (!m_cookie) {
            DWORD cookie = 0;
            HRESULT result = S_OK;
            if (m_notifications == nullptr)
                result = m_provider->QueryService(NOTIFICATIONS, notifications::IID_SERVICE,
                                                  m_notifications.put_void());
            if (SUCCEEDED(result))
                result = call(m_notifications.get(), notifications::LISTEN, m_listener->notification(), &cookie);
            if (FAILED(result))
                return false;
            m_cookie = cookie;
        }
        if (!m_viewsCookie) {
            DWORD cookie = 0;
            const auto view = static_cast<ViewNotification *>(m_listener.get());
            if (FAILED(call(m_views.get(), views::LISTEN, view, &cookie)))
                return false;
            m_viewsCookie = cookie;
        }
        return true;
    }

    int interfaces() const override { return m_layout->build; }

    QList<win::VirtualDesktop> all() override
    {
        const QSet<QUuid> withWindows = desktopsWithWindows();
        const bool inWindows10 = m_layout->name == 0;
        const bool named = !inWindows10 || win::build() >= names::FIRST_BUILD;
        winrt::com_ptr<IObjectArray> array;
        check_hresult(callForMonitors(m_layout->all, array.put()));
        QList<win::VirtualDesktop> desktops;
        forEach(array.get(), inWindows10 && named ? names::IID_DESKTOP : m_layout->desktop, [&](IUnknown *desktop) {
            win::VirtualDesktop entry{.id = idOf(desktop)};
            if (named) {
                HSTRING name = nullptr;
                check_hresult(call(desktop, inWindows10 ? names::NAME : m_layout->name, &name));
                entry.name = take(name).trimmed();
            }
            entry.hasWindows = withWindows.contains(entry.id);
            desktops.append(entry);
        });
        return desktops;
    }

    QUuid current() override
    {
        Object desktop;
        check_hresult(callForMonitors(m_layout->current, desktop.put()));
        return idOf(desktop.get());
    }

    std::optional<win::Pinned> pinned(HWND window) override
    {
        Object view;
        // Menus, the desktop and other system windows don't have a view
        if (FAILED(call(m_views.get(), views::OF_WINDOW, window, view.put())) || view == nullptr
            || !isInSwitchers(view.get()))
            return std::nullopt;
        return win::Pinned{.window = isPinned(view.get()), .app = isAppPinned(view.get())};
    }

    void switchTo(const QUuid &desktop) override
    {
        const Object target = find(desktop);
        // Otherwise the focus can stay on a window of the previous desktop
        AllowSetForegroundWindow(ASFW_ANY);
        check_hresult(callForMonitors(m_layout->switchTo, target.get()));
    }

    QUuid create() override
    {
        Object desktop;
        check_hresult(callForMonitors(m_layout->create, desktop.put()));
        return idOf(desktop.get());
    }

    void remove(const QUuid &desktop, const QUuid &other) override
    {
        const Object gone = find(desktop), next = find(other);
        check_hresult(call(m_manager.get(), m_layout->remove, gone.get(), next.get()));
    }

    void rename(const QUuid &desktop, const QString &name) override
    {
        const Object target = find(desktop);
        const winrt::hstring text = toHstring(name);
        if (m_layout->setName != 0)
            check_hresult(call(m_manager.get(), m_layout->setName, target.get(), textOf(text)));
        else if (m_namesManager != nullptr)
            check_hresult(call(m_namesManager.get(), names::SET_NAME, target.get(), textOf(text)));
        else
            throw winrt::hresult_not_implemented(L"This version of Windows has no names for desktops");
    }

    void setWallpaper(const QUuid &desktop, const QString &path) override
    {
        requireWallpapers();
        const Object target = find(desktop);
        const winrt::hstring text = toHstring(path);
        check_hresult(call(m_manager.get(), m_layout->setWallpaper, target.get(), textOf(text)));
    }

    void setWallpaperOfAll(const QString &path) override
    {
        requireWallpapers();
        const winrt::hstring text = toHstring(path);
        check_hresult(call(m_manager.get(), m_layout->setWallpaperOfAll, textOf(text)));
    }

    void move(HWND window, const QUuid &desktop) override
    {
        const Object view = viewOf(window), target = find(desktop);
        check_hresult(call(m_manager.get(), manager::MOVE_VIEW, view.get(), target.get()));
    }

    void pinWindow(HWND window, bool pin) override
    {
        const Object view = viewOf(window);
        check_hresult(call(m_pinned.get(), pin ? pinned::ADD_VIEW : pinned::REMOVE_VIEW, view.get()));
    }

    void pinApp(HWND window, bool pin) override
    {
        const Object view = viewOf(window);
        // Task View also does nothing for windows without an app
        if (const AppId app = appOf(view.get()))
            check_hresult(call(m_pinned.get(), pin ? pinned::ADD_APP : pinned::REMOVE_APP, LPCWSTR(app.get())));
    }

private:
    struct FreeText
    {
        void operator()(wchar_t *text) const { CoTaskMemFree(text); }
    };
    using AppId = std::unique_ptr<wchar_t, FreeText>;

    // Also creates the manager
    const Layout *findLayout()
    {
        for (const Layout &layout : LAYOUTS) {
            if (canHave(layout, win::build())
                && SUCCEEDED(m_provider->QueryService(MANAGER, layout.manager, m_manager.put_void())))
                return &layout;
        }
        throw winrt::hresult_no_interface(winrt::hstring(L"YASB doesn't know the virtual desktops of Windows build "
                                                         + std::to_wstring(win::build())));
    }

    // Adds the monitor parameter for versions that need it. Null means all monitors.
    template<typename Argument>
    HRESULT callForMonitors(int method, Argument argument)
    {
        return m_layout->perMonitor ? call(m_manager.get(), method, HWND(nullptr), argument)
                                    : call(m_manager.get(), method, argument);
    }

    template<typename Function>
    static void forEach(IObjectArray *array, const IID &id, Function function)
    {
        UINT count = 0;
        check_hresult(array->GetCount(&count));
        for (UINT index = 0; index < count; ++index) {
            Object item;
            check_hresult(array->GetAt(index, id, item.put_void()));
            function(item.get());
        }
    }

    static QUuid idOf(IUnknown *desktop)
    {
        GUID id = {};
        check_hresult(call(desktop, desktop::ID, &id));
        return id;
    }

    static bool isInSwitchers(IUnknown *view)
    {
        UINT shown = 0;
        return SUCCEEDED(call(view, view::IN_SWITCHERS, &shown)) && shown != 0;
    }

    // Some system windows have no app
    static AppId appOf(IUnknown *view)
    {
        wchar_t *id = nullptr;
        return AppId(SUCCEEDED(call(view, view::APP_ID, &id)) ? id : nullptr);
    }

    bool isPinned(IUnknown *view)
    {
        BOOL pinned = FALSE;
        return SUCCEEDED(call(m_pinned.get(), pinned::HAS_VIEW, view, &pinned)) && pinned;
    }

    bool isAppPinned(IUnknown *view)
    {
        const AppId app = appOf(view);
        BOOL pinned = FALSE;
        return app != nullptr && SUCCEEDED(call(m_pinned.get(), pinned::HAS_APP, LPCWSTR(app.get()), &pinned))
               && pinned;
    }

    QSet<QUuid> desktopsWithWindows()
    {
        // Explorer has a view for each of the hundreds of windows, and every query is a call to Explorer. Only visible
        // windows are shown in Alt+Tab, including the ones on other desktops.
        QSet<QUuid> desktops;
        for (const HWND window : win::topLevelWindows()) {
            if (!IsWindowVisible(window))
                continue;
            Object view;
            GUID id = {};
            // The window may have been closed in the meantime, and some system windows have no view
            if (SUCCEEDED(call(m_views.get(), views::OF_WINDOW, window, view.put())) && view != nullptr
                && isInSwitchers(view.get()) && SUCCEEDED(call(view.get(), view::DESKTOP_ID, &id))
                && !desktops.contains(id) && !isPinned(view.get()) && !isAppPinned(view.get()))
                desktops.insert(id);
        }
        return desktops;
    }
    Object find(const QUuid &desktop)
    {
        const GUID id = desktop;
        Object found;
        check_hresult(call(m_manager.get(), m_layout->find, &id, found.put()));
        return found;
    }

    Object viewOf(HWND window)
    {
        Object view;
        check_hresult(call(m_views.get(), views::OF_WINDOW, window, view.put()));
        return view;
    }

    void requireWallpapers() const
    {
        if (m_layout->setWallpaper == 0)
            throw winrt::hresult_not_implemented(L"Only Windows 11 has a wallpaper for each desktop");
    }

    winrt::com_ptr<IServiceProvider> m_provider;
    Object m_manager;
    const Layout *m_layout;
    Object m_namesManager;
    Object m_views;
    Object m_pinned;
    Object m_notifications;
    std::unique_ptr<Listener, ReleaseListener> m_listener;
    std::optional<DWORD> m_cookie;
    std::optional<DWORD> m_viewsCookie;
};

} // namespace

std::unique_ptr<win::VirtualDesktops> win::VirtualDesktops::connect(std::function<void()> changed)
{
    return std::make_unique<ExplorerDesktops>(std::move(changed));
}

bool win::VirtualDesktops::canSetWallpaper()
{
    return build() >= FIRST_BUILD_WITH_WALLPAPERS;
}
