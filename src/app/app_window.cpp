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

QWindow *appwindow::show(QQmlEngine *engine, const QString &file, const QVariantMap &properties)
{
    if (QWindow *open = windows.value(file)) {
        open->raise();
        open->requestActivate();
        return open;
    }
    QQmlComponent component(engine, QUrl::fromLocalFile(u"%1/Yasb/%2.qml"_s.arg(paths::qmlDir(), file)));
    std::unique_ptr<QObject> created(component.createWithInitialProperties(properties));
    auto *window = qobject_cast<QWindow *>(created.get());
    if (window == nullptr) {
        qCritical().noquote() << u"Could not show %1: %2"_s.arg(file, component.errorString());
        return nullptr;
    }
    created.release();
    for (const QVariant &value : properties) {
        auto *object = value.value<QObject *>();
        if (object != nullptr && object->parent() == nullptr)
            object->setParent(window);
    }
    windows.insert(file, window);
    QObject::connect(window, &QWindow::visibleChanged, window, [file, window](bool visible) {
        if (!visible && windows.remove(file))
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
