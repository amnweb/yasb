#pragma once

#include "win/windows.h"

#include <QPointer>
#include <QQuickItem>
#include <QtQmlIntegration/qqmlintegration.h>

#include <dwmapi.h>

// Shows a live preview of another window at the position of this item. Windows draws it on top of YASB's window, so no
// other item can be visible there. It uses the visibility, opacity and clipping of the item and its parents.
class WindowThumbnail : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    // The window that is shown
    Q_PROPERTY(int hwnd READ hwnd WRITE setHwnd NOTIFY hwndChanged)
    // The size of the window in pixels, or 0 if it is unknown
    Q_PROPERTY(int sourceWidth READ sourceWidth NOTIFY sourceSizeChanged)
    Q_PROPERTY(int sourceHeight READ sourceHeight NOTIFY sourceSizeChanged)

public:
    explicit WindowThumbnail(QQuickItem *parent = nullptr);
    ~WindowThumbnail() override;

    int hwnd() const { return m_hwnd; }
    void setHwnd(int hwnd);
    int sourceWidth() const { return m_source.width(); }
    int sourceHeight() const { return m_source.height(); }

Q_SIGNALS:
    void hwndChanged();
    void sourceSizeChanged();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    struct Place
    {
        QRect destination;
        QRect source;
        bool visible = false;
        int opacity = 0;

        bool operator==(const Place &) const = default;
    };

    void attach(QQuickWindow *window);
    void connectSource();
    void release();
    void readSourceSize();
    void setSourceSize(QSize size);
    void place();

    int m_hwnd = 0;
    QSize m_source{0, 0};
    HTHUMBNAIL m_thumbnail = nullptr;
    // The last values that were passed to Windows
    std::optional<Place> m_place;
    QPointer<QQuickWindow> m_window;
};
