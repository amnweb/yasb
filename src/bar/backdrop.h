#pragma once

#include "win/window/composition.h"

#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtQmlIntegration/qqmlintegration.h>

// Adds blur behind an item in a popup window if the bar has a backdrop
class Backdrop : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *item READ item WRITE setItem NOTIFY itemChanged)
    // The bar whose backdrop setting is used
    Q_PROPERTY(QQuickWindow *bar READ bar WRITE setBar NOTIFY barChanged)

public:
    using QObject::QObject;

    QQuickItem *item() const { return m_item; }
    void setItem(QQuickItem *item);
    QQuickWindow *bar() const { return m_bar; }
    void setBar(QQuickWindow *bar);

Q_SIGNALS:
    void itemChanged();
    void barChanged();

private:
    void attach();
    void follow();

    struct Shown
    {
        QRectF window;
        QRectF item;
        qreal radius = 0;
        qreal opacity = 0;

        bool operator==(const Shown &) const = default;
    };

    QPointer<QQuickItem> m_item;
    QPointer<QQuickWindow> m_bar;
    QPointer<QQuickWindow> m_window;
    QPointer<win::BackdropWindow> m_backdrop;
    std::optional<Shown> m_shown;
};
