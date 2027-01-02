#include "services/wallpapers/wallpaper_transition.h"

#include "core/background.h"
#include "services/wallpapers/transition_effects.h"
#include "services/wallpapers/wallpaper_layout.h"
#include "win/window/compositor.h"
#include "win/window/desktop.h"

#include <QFileInfo>
#include <QTimer>

#include <winrt/Windows.Foundation.Collections.h>

namespace {

constexpr wchar_t WINDOW_CLASS[] = L"YasbWallpaperTransition";
// Undocumented message that makes the desktop window of Windows move the wallpaper to a separate WorkerW window behind
// the icons
constexpr UINT SPAWN_WORKER = 0x052C;

QList<QRect> monitorAreas()
{
    QList<QRect> areas;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR, HDC, RECT *area, LPARAM found) -> BOOL {
            reinterpret_cast<QList<QRect> *>(found)->append(
                {area->left, area->top, area->right - area->left, area->bottom - area->top});
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&areas));
    return areas;
}

// The copy of the wallpaper created by Windows. It is written some time after the wallpaper was changed.
QString windowsCopy()
{
    return qEnvironmentVariable("APPDATA") + u"/Microsoft/Windows/Themes/TranscodedWallpaper"_s;
}

// Returns the window behind the desktop icons, or null
HWND wallpaperWindow()
{
    const HWND desktop = FindWindowW(L"Progman", nullptr);
    if (desktop == nullptr)
        return nullptr;
    SendMessageTimeoutW(desktop, SPAWN_WORKER, 0, 0, SMTO_NORMAL, 1000, nullptr);
    HWND worker = FindWindowExW(desktop, nullptr, L"WorkerW", nullptr);
    // Before Windows 11 24H2, it is a separate window behind the one with the icons
    for (HWND icons = nullptr; worker == nullptr;) {
        icons = FindWindowExW(nullptr, icons, nullptr, nullptr);
        if (icons == nullptr)
            return nullptr;
        if (FindWindowExW(icons, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr)
            worker = FindWindowExW(nullptr, icons, L"WorkerW", nullptr);
    }
    ShowWindow(worker, SW_SHOW);
    return worker;
}

} // namespace

TransitionPlan TransitionPlan::make(const TransitionRequest &request, const QList<QRect> &monitors, WallpaperFit fit)
{
    // These styles show one picture across all monitors
    const bool isAcross = fit == WallpaperFit::Span || fit == WallpaperFit::Tile;
    TransitionPlan plan{.path = request.path};
    QRect desktop;
    for (const QRect &monitor : monitors)
        desktop |= monitor;
    const bool isForAll = request.monitor.isNull();
    if (!isForAll && isAcross)
        return plan;
    for (const QRect &monitor : monitors) {
        if (!isForAll && monitor != request.monitor)
            continue;
        plan.areas.append(monitor.translated(-desktop.topLeft()));
        if (request.shownOnEach.isEmpty() || !isForAll || isAcross)
            continue;
        const auto own = std::ranges::find(request.shownOnEach, monitor, &std::pair<QRect, QString>::first);
        plan.shown.append(own != request.shownOnEach.end() ? own->second : QString());
    }
    if (plan.shown.isEmpty())
        plan.shown = {!isForAll || QFileInfo(request.shown).isFile() ? request.shown : windowsCopy()};
    return plan;
}

TransitionPlan::Images TransitionPlan::load(const WallpaperSettings &settings) const
{
    Images images;
    const auto unreadable = [](const QString &path) {
        qWarning().noquote() << "Could not read" << path << "so the wallpaper is set without a transition";
        return Images();
    };
    const bool isForAll = shown.size() == 1;
    for (qsizetype index = 0; index < shown.size(); ++index) {
        const QImage picture = wallpaper_layout::read(shown[index]);
        if (picture.isNull())
            return unreadable(shown[index]);
        // Windows treats a wallpaper that is only set for one monitor separately
        images.before += wallpaper_layout::onMonitors(picture, isForAll ? areas : QList{areas[index]}, settings);
    }
    const QImage picture = wallpaper_layout::read(path);
    if (picture.isNull())
        return unreadable(path);
    images.after = wallpaper_layout::onMonitors(picture, areas, settings);
    return images;
}

struct WallpaperTransition::Native
{
    HWND window = nullptr;
    winrt::Windows::UI::Composition::Desktop::DesktopWindowTarget target{nullptr};
    std::unique_ptr<win::ImageSurfaces> surfaces;

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        auto *transition = reinterpret_cast<WallpaperTransition *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_DESTROY && transition != nullptr) {
            transition->m_native->window = nullptr;
            // Delay this, because a handler can set the wallpaper
            QMetaObject::invokeMethod(transition, &WallpaperTransition::windowDestroyed, Qt::QueuedConnection);
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    // Creates a child window that covers the window with the wallpaper. Returns whether it was successful.
    bool create(WallpaperTransition *transition)
    {
        static const ATOM windowClass = [] {
            WNDCLASSW description{};
            description.lpfnWndProc = procedure;
            description.hInstance = GetModuleHandleW(nullptr);
            description.lpszClassName = WINDOW_CLASS;
            return RegisterClassW(&description);
        }();
        const HWND parent = wallpaperWindow();
        RECT area;
        if (windowClass == 0 || parent == nullptr || !GetClientRect(parent, &area)) {
            qWarning() << "Windows has no window with the wallpaper, so it is set without a transition";
            return false;
        }
        // Without a redirection surface, the window only shows its visuals
        window = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TRANSPARENT, WINDOW_CLASS, nullptr, WS_CHILD, 0, 0,
                                 area.right, area.bottom, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (window == nullptr) {
            qWarning().noquote() << "Could not create the window for a wallpaper transition:" << win::errorText();
            return false;
        }
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(transition));
        SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
        return true;
    }
};

WallpaperTransition::WallpaperTransition(const TransitionRequest &request)
    : m_request(request)
    , m_native(std::make_unique<Native>())
{
}

WallpaperTransition::~WallpaperTransition() = default;

void WallpaperTransition::start()
{
    const WallpaperSettings settings = WallpaperSettings::read();
    const TransitionPlan plan = TransitionPlan::make(m_request, monitorAreas(), settings.fit);
    if (plan.areas.isEmpty() || !m_native->create(this)) {
        finish();
        close();
        return;
    }
    background::run(
        this, [plan, settings] { return plan.load(settings); },
        [this, plan](const TransitionPlan::Images &images, const QString &) {
            if (!m_closed)
                show(plan, images);
        },
        u"Could not prepare a wallpaper transition"_s);
}

void WallpaperTransition::show(const TransitionPlan &plan, const TransitionPlan::Images &images)
{
    namespace composition = winrt::Windows::UI::Composition;
    bool isShown = false;
    // Windows may have destroyed the window in the meantime
    if (!images.after.isEmpty() && m_native->window != nullptr) {
        try {
            const composition::Compositor compositor = win::compositor();
            m_native->surfaces = std::make_unique<win::ImageSurfaces>();
            const auto root = compositor.CreateContainerVisual();
            for (qsizetype index = 0; index < plan.areas.size(); ++index) {
                const QRect area = plan.areas[index];
                const auto monitor = compositor.CreateContainerVisual();
                monitor.Offset({float(area.x()), float(area.y()), 0});
                monitor.Size({float(area.width()), float(area.height())});
                monitor.Clip(compositor.CreateInsetClip());
                const auto old = compositor.CreateSpriteVisual();
                old.Size(monitor.Size());
                old.Brush(compositor.CreateSurfaceBrush(m_native->surfaces->create(images.before[index])));
                monitor.Children().InsertAtTop(old);
                transition_effects::play(
                    m_request.effect, {compositor, monitor, old,
                                       compositor.CreateSurfaceBrush(m_native->surfaces->create(images.after[index])),
                                       area.size(), std::chrono::milliseconds(m_request.duration)});
                root.Children().InsertAtTop(monitor);
            }
            m_native->target = win::createWindowTarget(m_native->window, false);
            m_native->target.Root(root);
            ShowWindow(m_native->window, SW_SHOWNA);
            isShown = true;
        } catch (...) {
            background::caught(u"Could not show a wallpaper transition"_s);
        }
    }
    if (!isShown) {
        finish();
        close();
        return;
    }
    // The animation is played by Windows, so this timer only reports when it has finished
    QTimer::singleShot(m_request.duration, this, &WallpaperTransition::finish);
}

void WallpaperTransition::finish()
{
    if (std::exchange(m_playing, false))
        emit finished();
}

void WallpaperTransition::windowDestroyed()
{
    // This happens when the new wallpaper was set, or earlier if something else changed the desktop
    if (m_playing)
        qWarning() << "Windows ended a wallpaper transition early, so the wallpaper is set now";
    finish();
    close();
}

void WallpaperTransition::close()
{
    if (std::exchange(m_closed, true))
        return;
    if (m_native->target) {
        try {
            m_native->target.Root(nullptr);
            m_native->target.Close();
        } catch (const winrt::hresult_error &) {
            // The compositor was destroyed together with the window
        }
        m_native->target = nullptr;
    }
    m_native->surfaces.reset();
    if (m_native->window != nullptr) {
        SetWindowLongPtrW(m_native->window, GWLP_USERDATA, 0);
        DestroyWindow(std::exchange(m_native->window, nullptr));
    }
    emit closed();
    deleteLater();
}
