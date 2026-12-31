#include "app/tool_window.h"

#include "core/paths.h"
#include "win/window/dwm.h"
#include "win/window/title_bar.h"
#include "win/window/window_place.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QWindow>

namespace {

QString pipeOf(const QString &name)
{
    return u"yasb_"_s + name.toLower();
}

} // namespace

ToolWindow::ToolWindow(const QString &name, QVariantMap properties)
    : m_name(name)
    , m_engine(std::make_unique<QQmlEngine>())
{
    m_engine->addImportPath(paths::qmlDir());
    properties[u"iconSource"_s] = QUrl::fromLocalFile(paths::appIcon());
    QQmlComponent component(m_engine.get(),
                            QUrl::fromLocalFile(u"%1/Yasb/%2/%2Window.qml"_s.arg(paths::qmlDir(), name)));
    QObject *const created = component.createWithInitialProperties(properties);
    m_window.reset(qobject_cast<QWindow *>(created));
    if (!m_window) {
        delete created;
        qCritical().noquote() << "Could not open YASB" << name << "-" << component.errorString();
        return;
    }
    m_window->setProperty("mica", win::enableMica(reinterpret_cast<HWND>(m_window->winId())));
    win::extendIntoTitleBar(m_window.get());
    win::showInPlace(m_window.get(), name);
}

ToolWindow::~ToolWindow() = default;

void ToolWindow::listen(const std::function<void(const QString &)> &told)
{
    auto *server = new QLocalServer(m_window.get());
    server->setSocketOptions(QLocalServer::UserAccessOption);
    QObject::connect(server, &QLocalServer::newConnection, m_window.get(), [server, window = m_window.get(), told] {
        QLocalSocket *const socket = server->nextPendingConnection();
        QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        const auto read = [socket, window, told] {
            if (!socket->canReadLine())
                return;
            const QString text = QString::fromUtf8(socket->readLine()).trimmed();
            window->setWindowStates(window->windowStates() & ~Qt::WindowMinimized);
            window->raise();
            window->requestActivate();
            if (told)
                told(text);
        };
        QObject::connect(socket, &QLocalSocket::readyRead, window, read);
        read();
    });
    if (!server->listen(pipeOf(m_name)))
        qWarning().noquote() << "Could not listen for another start:" << server->errorString();
}

bool ToolWindow::tellOpen(const QString &name, const QString &text)
{
    const HANDLE pipe = CreateFileW(win::wide(u"\\\\.\\pipe\\"_s + pipeOf(name)), GENERIC_WRITE, 0, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE)
        return false;
    AllowSetForegroundWindow(ASFW_ANY);
    const QByteArray line = text.toUtf8() + '\n';
    DWORD written = 0;
    const bool sent = WriteFile(pipe, line.constData(), DWORD(line.size()), &written, nullptr);
    CloseHandle(pipe);
    return sent;
}
