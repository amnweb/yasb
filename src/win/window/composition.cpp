#include "win/window/composition.h"

#include "win/events/window_messages.h"
#include "win/text.h"
#include "win/window/compositor.h"
#include "win/window/region.h"

#include <QDebug>
#include <QWindow>

#include <dwmapi.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace composition = winrt::Windows::UI::Composition;

namespace {

// DWMWA_USE_HOSTBACKDROPBRUSH is available since Windows 11
constexpr int HOST_BACKDROP_BUILD = 22000;
constexpr wchar_t BACKDROP_CLASS[] = L"YasbBackdrop";

QList<win::BackdropWindow *> backdrops;

void registerBackdropClass()
{
    static const ATOM registered = [] {
        WNDCLASSW windowClass{};
        windowClass.lpfnWndProc = DefWindowProcW;
        windowClass.hInstance = GetModuleHandleW(nullptr);
        windowClass.lpszClassName = BACKDROP_CLASS;
        return RegisterClassW(&windowClass);
    }();
    winrt::check_bool(registered != 0);
}

} // namespace

struct win::BackdropWindow::Visuals
{
    struct Shape
    {
        composition::SpriteVisual sprite{nullptr};
        composition::CompositionRoundedRectangleGeometry geometry{nullptr};
    };

    composition::Desktop::DesktopWindowTarget target{nullptr};
    composition::ContainerVisual root{nullptr};
    composition::CompositionBackdropBrush brush{nullptr};
    std::vector<Shape> shapes;

    // The current state, so that nothing is drawn again without a change
    struct Drawn
    {
        QRectF area;
        QList<BackdropShape> shapes;
        QString path;
        qreal scale = 0;
        QSize size;

        bool operator==(const Drawn &) const = default;
    };
    std::optional<Drawn> drawn;
};

bool win::hostBackdropSupported()
{
    return build() >= HOST_BACKDROP_BUILD;
}

win::BackdropWindow *win::BackdropWindow::create(QWindow *window)
{
    auto backdrop = std::unique_ptr<BackdropWindow>(new BackdropWindow(window));
    try {
        registerBackdropClass();
        backdrop->m_handle = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT,
            BACKDROP_CLASS, nullptr, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        winrt::check_pointer(backdrop->m_handle);
        // A layered and transparent window lets mouse events through, even where it has no visuals
        winrt::check_bool(SetLayeredWindowAttributes(backdrop->m_handle, 0, 255, LWA_ALPHA));
        const BOOL enabled = TRUE;
        winrt::check_hresult(
            DwmSetWindowAttribute(backdrop->m_handle, DWMWA_USE_HOSTBACKDROPBRUSH, &enabled, sizeof enabled));

        Visuals &visuals = *(backdrop->m_visuals = std::make_unique<Visuals>());
        visuals.brush = win::compositor().CreateHostBackdropBrush();
        visuals.root = win::compositor().CreateContainerVisual();
        visuals.root.Clip(win::compositor().CreateInsetClip());
        visuals.root.Opacity(float(window->opacity()));
        visuals.target = createWindowTarget(backdrop->m_handle, false);
        visuals.target.Root(visuals.root);
    } catch (const winrt::hresult_error &error) {
        qCritical().noquote() << "Could not create the blur behind a window:" << win::text(error.message());
        return nullptr;
    }
    backdrop->setParent(window);
    onMessage(WM_WINDOWPOSCHANGED, backdrop.get(),
              [self = backdrop.get()](HWND target, WPARAM, LPARAM) -> std::optional<LRESULT> {
                  if (target == self->m_owner)
                      self->follow();
                  return std::nullopt;
              });
    window->installEventFilter(backdrop.get());
    connect(window, &QWindow::opacityChanged, backdrop.get(), &BackdropWindow::setOpacity);
    backdrop->follow();
    return backdrop.release();
}

win::BackdropWindow::BackdropWindow(QWindow *window)
    : m_window(window)
    , m_owner(reinterpret_cast<HWND>(window->winId()))
{
    m_update.setSingleShot(true);
    m_update.setInterval(0);
    connect(&m_update, &QTimer::timeout, this, [this] {
        syncGeometry();
        try {
            render();
        } catch (const winrt::hresult_error &error) {
            qCritical().noquote() << "Could not update the blur behind a window:" << win::text(error.message());
        }
    });
    backdrops.append(this);
}

win::BackdropWindow::~BackdropWindow()
{
    backdrops.removeOne(this);
    if (m_visuals && m_visuals->target) {
        try {
            m_visuals->target.Root(nullptr);
            m_visuals->target.Close();
        } catch (const winrt::hresult_error &) {
            // The compositor has already been destroyed together with its visuals
        }
    }
    m_visuals.reset();
    if (m_handle != nullptr)
        DestroyWindow(m_handle);
}

void win::BackdropWindow::setShapes(const QRectF &area, const QList<BackdropShape> &shapes, const QString &path)
{
    m_area = area;
    m_shapes = shapes;
    m_path = path;
    m_update.start();
}

void win::BackdropWindow::setOpacity(qreal opacity)
{
    m_visuals->root.Opacity(float(opacity));
}

bool win::BackdropWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window && event->type() == QEvent::DevicePixelRatioChange)
        follow();
    return false;
}

void win::BackdropWindow::follow()
{
    syncGeometry();
    m_update.start();
}

void win::BackdropWindow::syncGeometry()
{
    // Moving the window sends messages that call this function again
    if (m_syncing)
        return;
    const QScopedValueRollback guard(m_syncing, true);
    RECT wanted, current;
    if (!GetWindowRect(m_owner, &wanted))
        return;
    const bool topmost = GetWindowLongPtrW(m_owner, GWL_EXSTYLE) & WS_EX_TOPMOST;
    if (topmost != bool(GetWindowLongPtrW(m_handle, GWL_EXSTYLE) & WS_EX_TOPMOST))
        SetWindowPos(m_handle, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
    const BOOL visible = IsWindowVisible(m_owner);
    GetWindowRect(m_handle, &current);
    if (EqualRect(&wanted, &current) && visible == IsWindowVisible(m_handle)
        && GetWindow(m_handle, GW_HWNDPREV) == m_owner)
        return;
    if (!SetWindowPos(m_handle, m_owner, wanted.left, wanted.top, wanted.right - wanted.left,
                      wanted.bottom - wanted.top, SWP_NOACTIVATE | (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW)))
        qWarning().noquote() << "Could not position the blur behind a window:" << errorText();
}

void win::BackdropWindow::render()
{
    RECT bounds;
    if (!GetWindowRect(m_owner, &bounds))
        return;
    const QSize size(bounds.right - bounds.left, bounds.bottom - bounds.top);
    const qreal scale = m_window->devicePixelRatio();
    Visuals &visuals = *m_visuals;
    const Visuals::Drawn wanted{m_area, m_shapes, m_path, scale, size};
    if (visuals.drawn == wanted)
        return;

    QList<BackdropShape> shapes = m_shapes;
    if (!m_path.isEmpty()) {
        const HRGN region = svgRegion(m_path, m_area.topLeft(), size, scale);
        // After a successful call, the region belongs to Windows
        if (region == nullptr || !SetWindowRgn(m_handle, region, TRUE)) {
            qWarning() << "The bar's backdropPath could not be used, so it has no blur";
            DeleteObject(region);
            return;
        }
        m_hasRegion = true;
        visuals.root.Offset({0, 0, 0});
        visuals.root.Size({float(size.width()), float(size.height())});
        shapes = {{QRectF(QPointF(), QSizeF(size) / scale), 0}};
    } else {
        if (m_hasRegion)
            SetWindowRgn(m_handle, nullptr, TRUE);
        m_hasRegion = false;
        visuals.root.Offset({float(m_area.x() * scale), float(m_area.y() * scale), 0});
        visuals.root.Size({float(m_area.width() * scale), float(m_area.height() * scale)});
    }
    while (visuals.shapes.size() > size_t(shapes.size())) {
        visuals.root.Children().Remove(visuals.shapes.back().sprite);
        visuals.shapes.pop_back();
    }
    for (qsizetype index = 0; index < shapes.size(); ++index) {
        if (size_t(index) == visuals.shapes.size()) {
            Visuals::Shape shape;
            shape.sprite = win::compositor().CreateSpriteVisual();
            shape.sprite.Brush(visuals.brush);
            shape.geometry = win::compositor().CreateRoundedRectangleGeometry();
            shape.sprite.Clip(win::compositor().CreateGeometricClip(shape.geometry));
            visuals.root.Children().InsertAtTop(shape.sprite);
            visuals.shapes.push_back(shape);
        }
        const auto &[area, radius] = shapes[index];
        const Visuals::Shape &shape = visuals.shapes[size_t(index)];
        shape.sprite.Offset({float(area.x() * scale), float(area.y() * scale), 0});
        shape.sprite.Size({float(area.width() * scale), float(area.height() * scale)});
        shape.geometry.Size(shape.sprite.Size());
        // Limited in the same way as the radius of a Rectangle in Qt Quick
        const float corner = float(std::max(0.0, std::min({radius, area.width() / 2, area.height() / 2})) * scale);
        shape.geometry.CornerRadius({corner, corner});
    }
    visuals.drawn = wanted;
}

void win::shutdownComposition()
{
    // The popup windows of widgets are destroyed later together with the QML engine
    const QList<BackdropWindow *> open = backdrops;
    qDeleteAll(open);
    shutdownCompositor();
}
