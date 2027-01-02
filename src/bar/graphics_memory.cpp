#include "bar/graphics_memory.h"

#include "bar/bar_window.h"

#include <QGuiApplication>

namespace {

GraphicsMemory *current = nullptr;

// Workaround for a bug in Qt 6.12: shapes with CurveRenderer are empty after a popup is opened again. Changing the
// renderer and restoring it fixes that.
void redrawShapes(const QQuickItem *item)
{
    constexpr char RENDERER[] = "preferredRendererType";
    for (QQuickItem *child : item->childItems()) {
        if (child->inherits("QQuickShape")) {
            const QMetaObject *meta = child->metaObject();
            const QMetaEnum types = meta->property(meta->indexOfProperty(RENDERER)).enumerator();
            const int curve = types.keyToValue("CurveRenderer"), geometry = types.keyToValue("GeometryRenderer");
            if (child->property(RENDERER).toInt() == curve) {
                child->setProperty(RENDERER, geometry);
                child->setProperty(RENDERER, curve);
            }
        }
        redrawShapes(child);
    }
}

void release(QQuickWindow *window)
{
    // Qt only releases the graphics memory if both are off
    window->setPersistentGraphics(false);
    window->setPersistentSceneGraph(false);
    window->releaseResources();
    window->setPersistentGraphics(true);
    window->setPersistentSceneGraph(true);
}

} // namespace

GraphicsMemory::GraphicsMemory(QObject *parent)
    : QObject(parent)
{
    current = this;
    // Qt doesn't tell us when it opens a new window, but Windows does
    m_hook = SetWinEventHook(
        EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr,
        [](HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
            if (current != nullptr)
                current->watchWindows();
        },
        GetCurrentProcessId(), GetCurrentThreadId(), WINEVENT_OUTOFCONTEXT);
    if (m_hook == nullptr)
        qCritical() << "SetWinEventHook failed, hidden windows keep their graphics memory";
}

GraphicsMemory::~GraphicsMemory()
{
    current = nullptr;
    if (m_hook != nullptr)
        UnhookWinEvent(m_hook);
}

void GraphicsMemory::watchWindows()
{
    for (QWindow *window : QGuiApplication::allWindows()) {
        auto *quick = qobject_cast<QQuickWindow *>(window);
        if (quick != nullptr && qobject_cast<BarWindow *>(quick) == nullptr && !m_windows.contains(quick))
            watch(quick);
    }
}

void GraphicsMemory::watch(QQuickWindow *window)
{
    m_windows.insert(window);
    connect(window, &QObject::destroyed, this, [this](QObject *gone) {
        m_windows.remove(gone);
        m_released.remove(gone);
    });
    connect(window, &QWindow::visibleChanged, this, [this, window](bool visible) {
        if (visible) {
            if (m_released.remove(window))
                redrawShapes(window->contentItem());
            return;
        }
        // Delay this, because YASB can hang if the window is still being hidden
        QTimer::singleShot(0, window, [memory = QPointer(this), window] {
            if (memory && !window->isVisible()) {
                release(window);
                memory->m_released.insert(window);
            }
        });
    });
}
