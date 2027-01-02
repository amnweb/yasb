#include "app/app_window.h"

#include "core/paths.h"
#include "win/window/dwm.h"

#include <QCoreApplication>
#include <QHash>
#include <QIcon>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QWindow>

namespace {
QHash<QString, QWindow *> windows;
} // namespace

QWindow *appwindow::show(QQmlEngine *engine, const QString &module, const QString &type, const QVariantMap &properties)
{
    if (QWindow *open = windows.value(type)) {
        open->raise();
        open->requestActivate();
        return open;
    }
    QQmlComponent component(engine);
    component.loadFromModule(module, type);
    std::unique_ptr<QObject> created(component.createWithInitialProperties(properties));
    auto *window = qobject_cast<QWindow *>(created.get());
    if (window == nullptr) {
        qCritical().noquote() << u"Could not show %1: %2"_s.arg(type, component.errorString());
        return nullptr;
    }
    created.release();
    for (const QVariant &value : properties) {
        auto *object = value.value<QObject *>();
        if (object != nullptr && object->parent() == nullptr)
            object->setParent(window);
    }
    windows.insert(type, window);
    QObject::connect(window, &QWindow::visibleChanged, window, [type, window](bool visible) {
        if (!visible && windows.remove(type))
            window->deleteLater();
    });
    window->setProperty("mica", win::enableMica(reinterpret_cast<HWND>(window->winId())));
    window->setIcon(QIcon(paths::appIcon()));
    window->show();
    window->requestActivate();
    return window;
}

void appwindow::closeAll()
{
    for (QWindow *window : windows.values())
        window->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}
