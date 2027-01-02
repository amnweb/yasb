#include "services/windows_desktops/desktops_service.h"

#include "services/common/shared.h"
#include "services/windows_desktops/desktops_worker.h"
#include "win/events/window_events.h"
#include "win/events/window_messages.h"
#include "win/window/desktop.h"

#include <QCoreApplication>
#include <QThread>

using namespace std::chrono_literals;

namespace {

HWND otherWindowInFront()
{
    static const QStringList notWindows = {u"Progman"_s, u"WorkerW"_s, u"Shell_TrayWnd"_s, u"Shell_SecondaryTrayWnd"_s};
    const HWND window = GetForegroundWindow();
    if (window == nullptr || win::processId(window) == GetCurrentProcessId()
        || notWindows.contains(win::className(window)))
        return nullptr;
    return window;
}

} // namespace

std::shared_ptr<DesktopsService> DesktopsService::shared()
{
    static std::weak_ptr<DesktopsService> known;
    return sharedIn(known, [] { return new DesktopsService; });
}

DesktopsService::DesktopsService(Connect connect, WindowInFront windowInFront)
    : m_windowInFront(windowInFront ? std::move(windowInFront) : otherWindowInFront)
    , m_thread(new QThread)
    , m_worker(new DesktopsWorker(std::move(connect)))
{
    m_thread->setObjectName(u"Virtual desktops"_s);
    m_worker->moveToThread(m_thread);
    QObject::connect(m_thread, &QThread::started, m_worker, &DesktopsWorker::open);
    QObject::connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);
    QObject::connect(m_worker, &DesktopsWorker::stateRead, this, [this](const State &state) {
        if (std::exchange(m_state, state) != state)
            emit changed();
        // Explorer doesn't send an event when a window is pinned
        readFront();
    });
    QObject::connect(m_worker, &DesktopsWorker::windowRead, this, [this](const Front &front) {
        if (std::exchange(m_front, front) != front)
            emit frontChanged();
    });

    // Read this in advance, so that a menu can show the right entries immediately
    win::WindowEvents *events = win::WindowEvents::instance();
    events->follow(EVENT_SYSTEM_FOREGROUND);
    QObject::connect(events, &win::WindowEvents::triggered, this, [this](DWORD event) {
        if (event == EVENT_SYSTEM_FOREGROUND)
            readFront();
    });
    // All windows of YASB receive this message twice, and a check requests all windows from Explorer. Only check once
    // after the last message.
    m_check.setSingleShot(true);
    m_check.setInterval(100ms);
    m_check.callOnTimeout(this, [this] {
        if (m_worker != nullptr)
            QMetaObject::invokeMethod(m_worker, &DesktopsWorker::check);
    });
    win::onMessage(RegisterWindowMessageW(L"TaskbarCreated"), this,
                   [this](HWND, WPARAM, LPARAM) -> std::optional<LRESULT> {
                       m_check.start();
                       return std::nullopt;
                   });
    // If a listener isn't unregistered, Explorer may reject the next one for a while
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        QMetaObject::invokeMethod(m_worker, &DesktopsWorker::close, Qt::QueuedConnection);
        m_worker = nullptr;
        if (!m_thread->wait(500ms))
            qWarning() << "Explorer doesn't answer, so it still tells YASB of virtual desktops";
    });
    m_thread->start();
}

DesktopsService::~DesktopsService()
{
    if (m_worker != nullptr)
        QMetaObject::invokeMethod(m_worker, &DesktopsWorker::close, Qt::QueuedConnection);
}

void DesktopsService::readFront()
{
    const HWND window = m_windowInFront();
    if (window != nullptr && m_worker != nullptr)
        QMetaObject::invokeMethod(m_worker, [worker = m_worker, window] { worker->readWindow(window); });
}

void DesktopsService::request(const QString &what, std::function<void(win::VirtualDesktops &)> work)
{
    if (m_worker == nullptr)
        return;
    QMetaObject::invokeMethod(m_worker,
                              [worker = m_worker, what, work = std::move(work)] { worker->request(what, work); });
}
