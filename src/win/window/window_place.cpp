#include "win/window/window_place.h"

#include "win/events/window_messages.h"

#include <QEvent>
#include <QSettings>
#include <QTimer>
#include <QWindow>

namespace {

const QString PLACEMENT = u"window/placement"_s;
const QString MAXIMIZED = u"window/maximized"_s;

WINDOWPLACEMENT placementOf(HWND handle)
{
    WINDOWPLACEMENT placement{.length = sizeof placement};
    GetWindowPlacement(handle, &placement);
    return placement;
}

QRect toRect(const RECT &rect)
{
    return QRect(QPoint(rect.left, rect.top), QSize(rect.right - rect.left, rect.bottom - rect.top));
}

RECT fromRect(const QRect &rect)
{
    return {rect.x(), rect.y(), rect.x() + rect.width(), rect.y() + rect.height()};
}

// Moves the rectangle into the nearest screen and shrinks it if necessary. The coordinates of a window placement start
// at the work area of the screen, not at its corner.
QRect fitted(QRect place)
{
    const RECT rect = fromRect(place);
    MONITORINFO info{.cbSize = sizeof info};
    if (!GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &info))
        return place;
    const QRect screen(toRect(info.rcMonitor).topLeft(), toRect(info.rcWork).size());
    place.setSize(place.size().boundedTo(screen.size()));
    place.moveLeft(std::clamp(place.x(), screen.x(), screen.x() + screen.width() - place.width()));
    place.moveTop(std::clamp(place.y(), screen.y(), screen.y() + screen.height() - place.height()));
    return place;
}

class SaveOnClose : public QObject
{
public:
    SaveOnClose(QWindow *window, const QString &name)
        : QObject(window)
        , m_handle(reinterpret_cast<HWND>(window->winId()))
        , m_name(name)
    {
        window->installEventFilter(this);
    }

    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Close) {
            const WINDOWPLACEMENT placement = placementOf(m_handle);
            QSettings settings(u"YASB"_s, m_name);
            settings.setValue(PLACEMENT, toRect(placement.rcNormalPosition));
            settings.setValue(MAXIMIZED, placement.showCmd == SW_MAXIMIZE);
        }
        return false;
    }

private:
    HWND m_handle;
    QString m_name;
};

} // namespace

void win::showInPlace(QWindow *window, const QString &name)
{
    const HWND handle = reinterpret_cast<HWND>(window->winId());
    const QSettings settings(u"YASB"_s, name);
    if (const QRect saved = settings.value(PLACEMENT).toRect(); !saved.isEmpty()) {
        WINDOWPLACEMENT placement{.length = sizeof placement};
        placement.rcNormalPosition = fromRect(saved);
        // Keep the window hidden, because Qt will show it
        placement.showCmd = SW_HIDE;
        SetWindowPlacement(handle, &placement);
        // Check it again, because the minimum size of the window can be larger with the scale factor of this screen
        placement = placementOf(handle);
        placement.rcNormalPosition = fromRect(fitted(toRect(placement.rcNormalPosition)));
        placement.showCmd = SW_HIDE;
        SetWindowPlacement(handle, &placement);
    }
    new SaveOnClose(window, name);
    // Qt overwrites the restored position when the window is maximized, so set it again afterwards
    onMessage(WM_SIZE, window, [window, handle](HWND target, WPARAM kind, LPARAM) -> std::optional<LRESULT> {
        if (target == handle && kind == SIZE_MAXIMIZED) {
            QTimer::singleShot(0, window, [handle, normal = placementOf(handle).rcNormalPosition] {
                WINDOWPLACEMENT placement = placementOf(handle);
                if (!EqualRect(&placement.rcNormalPosition, &normal)) {
                    placement.rcNormalPosition = normal;
                    SetWindowPlacement(handle, &placement);
                }
            });
        }
        return std::nullopt;
    });
    if (settings.value(MAXIMIZED).toBool())
        window->showMaximized();
    else
        window->show();
}
