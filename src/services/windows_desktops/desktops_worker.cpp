#include "services/windows_desktops/desktops_worker.h"

#include "core/background.h"
#include "win/text.h"

#include <QThread>

using namespace std::chrono_literals;

DesktopsWorker::DesktopsWorker(DesktopsService::Connect connect)
    : m_connect(std::move(connect))
    , m_again(this)
    , m_read(this)
{
    // Explorer rejects listeners for a moment during the sign-in and after a YASB process with a listener was killed.
    // There is no event when it accepts them again, so retry.
    m_again.setInterval(500ms);
    QObject::connect(&m_again, &QTimer::timeout, this, &DesktopsWorker::connectToExplorer);
    m_read.setSingleShot(true);
    m_read.setInterval(0ms);
    QObject::connect(&m_read, &QTimer::timeout, this, &DesktopsWorker::read);
}

void DesktopsWorker::open()
{
    // With a single-threaded apartment, the calls from Explorer are processed by the event loop of this thread
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    connectToExplorer();
}

void DesktopsWorker::close()
{
    m_again.stop();
    m_read.stop();
    m_desktops.reset();
    winrt::uninit_apartment();
    deleteLater();
    thread()->quit();
}

void DesktopsWorker::check()
{
    if (m_desktops != nullptr)
        read();
    else
        connectToExplorer();
}

void DesktopsWorker::connectToExplorer()
{
    if (m_desktops == nullptr) {
        try {
            m_desktops = m_connect([this] { readSoon(); });
        } catch (const winrt::hresult_no_interface &error) {
            // Stop until Explorer is restarted
            m_again.stop();
            failed(u"Virtual desktops don't work"_s, error);
            return;
        } catch (const winrt::hresult_error &error) {
            m_again.start();
            failed(u"Explorer doesn't answer about virtual desktops"_s, error);
            return;
        }
    }
    if (m_desktops->listen()) {
        m_again.stop();
        if (!std::exchange(m_problem, {}).isEmpty())
            qInfo() << "Listening for changes of virtual desktops again";
    } else {
        m_again.start();
        warnOnce(u"Explorer doesn't tell about changes of virtual desktops yet, so they are read twice a second"_s);
    }
    read();
}

void DesktopsWorker::readSoon()
{
    m_read.start();
}

void DesktopsWorker::read()
{
    if (m_desktops == nullptr)
        return;
    DesktopsService::State state;
    try {
        state.desktops = m_desktops->all();
        const QUuid current = m_desktops->current();
        const auto found = std::ranges::find(state.desktops, current, &win::VirtualDesktop::id);
        // A desktop was created or activated between the two calls. Explorer will send an event for it.
        if (found == state.desktops.end())
            return;
        state.current = int(found - state.desktops.begin()) + 1;
    } catch (const winrt::hresult_error &error) {
        failed(u"Could not read the virtual desktops"_s, error);
        m_desktops.reset();
        m_again.start();
        return;
    }
    emit stateRead(state);
}

void DesktopsWorker::readWindow(HWND window)
{
    if (m_desktops == nullptr)
        return;
    try {
        emit windowRead({window, m_desktops->pinned(window)});
    } catch (const winrt::hresult_error &error) {
        failed(u"Could not read whether a window is on every desktop"_s, error);
    }
}

void DesktopsWorker::request(const QString &what, const std::function<void(win::VirtualDesktops &)> &work)
{
    if (m_desktops == nullptr) {
        qWarning().noquote() << "Could not" << what << "- Explorer doesn't answer";
        return;
    }
    try {
        work(*m_desktops);
    } catch (...) {
        background::caught(u"Could not "_s + what);
    }
    readSoon();
}

void DesktopsWorker::failed(const QString &problem, const winrt::hresult_error &error)
{
    warnOnce(u"%1 - %2"_s.arg(problem, win::text(error.message()).trimmed()));
}

void DesktopsWorker::warnOnce(const QString &problem)
{
    if (std::exchange(m_problem, problem) != problem)
        qWarning().noquote() << problem;
}
