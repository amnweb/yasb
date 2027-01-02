#pragma once

#include "win/windows.h"

#include <QList>
#include <QObject>
#include <QRectF>
#include <QTimer>

#include <memory>

class QWindow;

namespace win {

// Whether this version of Windows supports the host backdrop brush, which is used for the blur behind bars and popups
bool hostBackdropSupported();

struct BackdropShape
{
    QRectF area;
    qreal radius = 0;

    bool operator==(const BackdropShape &) const = default;
};

// The blur behind a Qt window. It is a separate window directly behind it that ignores the mouse.
class BackdropWindow : public QObject
{
    Q_OBJECT

public:
    // Returns null and logs a warning if Windows doesn't support it. It is owned by the Qt window.
    static BackdropWindow *create(QWindow *window);
    ~BackdropWindow() override;

    HWND handle() const { return m_handle; }

    // Sets the blurred areas: a list of shapes in area, or an SVG path that starts at the top left corner of area. All
    // values are in window coordinates.
    void setShapes(const QRectF &area, const QList<BackdropShape> &shapes, const QString &path = {});
    void setOpacity(qreal opacity);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Visuals;

    explicit BackdropWindow(QWindow *window);
    void follow();
    void syncGeometry();
    void render();

    QWindow *m_window;
    HWND m_owner;
    HWND m_handle = nullptr;
    std::unique_ptr<Visuals> m_visuals;
    QTimer m_update;
    bool m_syncing = false;
    bool m_hasRegion = false;
    QRectF m_area;
    QList<BackdropShape> m_shapes;
    QString m_path;
};

// Shuts down the compositor. Must be called after all backdrops have been destroyed.
void shutdownComposition();

} // namespace win
