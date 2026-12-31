#include "app/alerts.h"

#include "core/paths.h"
#include "win/windows.h"

#include <QEventLoop>
#include <QGuiApplication>
#include <QHash>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTimer>
#include <QWindow>

namespace {

// Each alert has its own engine, so it also works if the QML of the bars fails to load or there is no bar yet
QHash<QWindow *, QQmlEngine *> alerts;

void show(const QString &title, const QString &message, const QString &details, const std::function<void()> &closed)
{
    // A new alert replaces an open one with the same title, for example if a broken file is saved several times
    for (QWindow *open : alerts.keys()) {
        if (open->property("heading") == title)
            open->close();
    }
    auto engine = std::make_unique<QQmlEngine>();
    QQmlComponent component(engine.get(), QUrl::fromLocalFile(paths::qmlDir() + u"/Yasb/Common/AlertDialog.qml"_s));
    std::unique_ptr<QObject> created(component.createWithInitialProperties(
        {{u"heading"_s, title}, {u"message"_s, message}, {u"details"_s, details}}));
    auto *dialog = qobject_cast<QWindow *>(created.get());
    if (dialog == nullptr) {
        qCritical().noquote() << u"Could not show the alert '%1': %2"_s.arg(title, component.errorString());
        if (closed)
            closed();
        return;
    }
    created.release();
    alerts.insert(dialog, engine.release());
    QObject::connect(dialog, &QWindow::visibleChanged, dialog, [dialog, closed](bool visible) {
        QQmlEngine *const engine = visible ? nullptr : alerts.take(dialog);
        if (engine == nullptr)
            return;
        dialog->deleteLater();
        engine->deleteLater();
        if (closed)
            closed();
    });
    dialog->show();
    dialog->requestActivate();
    if (QGuiApplication::platformName() == u"windows"_s)
        MessageBeep(MB_ICONERROR);
}

} // namespace

void showAlert(const QString &title, const QString &message, const QString &details, std::function<void()> closed)
{
    QTimer::singleShot(0, qApp, [=] { show(title, message, details, closed); });
}

void closeAlerts()
{
    for (QWindow *dialog : alerts.keys())
        dialog->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

void showFatalAlert(const QString &title, const QString &message, const QString &details)
{
    qCritical().noquote() << u"%1: %2\n%3"_s.arg(title, message, details);
    QEventLoop loop;
    showAlert(title, message, details, [&loop] { loop.quit(); });
    loop.exec();
    closeAlerts();
}
