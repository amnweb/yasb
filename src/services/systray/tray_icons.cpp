#include "services/systray/tray_icons.h"

#include "bar/app_bars.h"
#include "icons/extract.h"
#include "services/systray/tray_hook.h"
#include "services/systray/tray_monitor.h"
#include "win/system/process.h"

#include <QCoreApplication>
#include <QHash>
#include <QMutex>

#include <shellapi.h>

namespace {

TrayIcons *shared = nullptr;

// The provider can be called on any thread
QMutex imagesMutex;
QHash<int, QImage> images;

constexpr int CHECK_INTERVAL = 5000;
// Combines requests, because several widgets may ask after a restart of Explorer
constexpr int ASK_DELAY = 200;
// How long to wait for the tray thread when YASB exits
constexpr auto LONGEST_EXIT = std::chrono::seconds(3);

void notify(const TrayMessage &icon, UINT event)
{
    if (icon.callback == 0)
        return;
    POINT cursor{};
    GetCursorPos(&cursor);
    // Apps that use NOTIFYICON_VERSION_4 get the position of the cursor, all others the ID of their icon
    const bool modern = icon.version > NOTIFYICON_VERSION;
    const WPARAM wParam = modern ? WPARAM(LONG(MAKELONG(cursor.x, cursor.y))) : icon.number;
    const LPARAM lParam = modern ? LPARAM(LONG(MAKELONG(event, icon.number))) : LPARAM(event);
    SendNotifyMessageW(icon.window, icon.callback, wParam, lParam);
}

void act(const TrayMessage &icon, UINT event)
{
    if (!IsWindow(icon.window))
        return;
    // Allows the app to activate its menu or window
    AllowSetForegroundWindow(win::windowProcess(icon.window));
    notify(icon, event);
    if (icon.version >= NOTIFYICON_VERSION) {
        if (event == WM_LBUTTONUP)
            notify(icon, NIN_SELECT);
        else if (event == WM_RBUTTONUP)
            notify(icon, WM_CONTEXTMENU);
    }
}

} // namespace

QString TrayIcon::key() const
{
    return data.guid.isNull() ? data.program : data.guid.toString(QUuid::WithoutBraces);
}

QString TrayIcon::process() const
{
    return data.program.sliced(data.program.lastIndexOf(u'\\') + 1).section(u'.', 0, 0);
}

QString TrayIcon::url() const
{
    return u"image://systray/%1/%2"_s.arg(id).arg(revision);
}

bool TrayIcon::isHidden() const
{
    return (data.state & NIS_HIDDEN) != 0 || data.image.isNull();
}

void TrayIcon::merge(const TrayMessage &message)
{
    data.kind = message.kind;
    data.flags = message.flags;
    if (message.window != nullptr)
        data.window = message.window;
    if (message.number != 0)
        data.number = message.number;
    if (!message.program.isEmpty())
        data.program = message.program;
    if (message.version != 0)
        data.version = message.version;
    if ((message.flags & NIF_GUID) != 0)
        data.guid = message.guid;
    if ((message.flags & NIF_MESSAGE) != 0)
        data.callback = message.callback;
    if ((message.flags & NIF_TIP) != 0)
        data.tip = message.tip;
    if ((message.flags & NIF_ICON) != 0) {
        data.image = message.image;
        ++revision;
    }
    if ((message.flags & NIF_STATE) != 0)
        data.state = (data.state & ~message.stateMask) | (message.state & message.stateMask);
}

void TrayIcon::click(Qt::MouseButton button) const
{
    if (button == Qt::LeftButton) {
        act(data, WM_LBUTTONDOWN);
        act(data, WM_LBUTTONUP);
    } else if (button == Qt::RightButton) {
        act(data, WM_RBUTTONDOWN);
        act(data, WM_RBUTTONUP);
    } else if (button == Qt::MiddleButton) {
        act(data, WM_MBUTTONDOWN);
        act(data, WM_MBUTTONUP);
    }
}

void TrayIcon::doubleClick() const
{
    act(data, WM_LBUTTONDBLCLK);
}

TrayIcons *TrayIcons::instance(bool useHook)
{
    if (shared == nullptr)
        (new TrayIcons(QCoreApplication::instance()))->listen(useHook);
    return shared;
}

TrayIcons::TrayIcons(QObject *parent)
    : QObject(parent)
{
    if (shared == nullptr)
        shared = this;
    m_ask.setSingleShot(true);
    m_ask.setInterval(ASK_DELAY);
    connect(&m_ask, &QTimer::timeout, this, &TrayIcons::askApps);
    m_check.setInterval(CHECK_INTERVAL);
    connect(&m_check, &QTimer::timeout, this, &TrayIcons::removeClosed);
}

TrayIcons::~TrayIcons()
{
    stopListening();
    if (shared == this)
        shared = nullptr;
}

void TrayIcons::listen(bool useHook)
{
    if (useHook && TrayHook::isSupported())
        m_source = std::make_unique<TrayHook>();
    else
        m_source = std::make_unique<TrayMonitor>();
    // Queued, because the source emits these signals on its own thread
    connect(m_source.get(), &TraySource::received, this, &TrayIcons::receive, Qt::QueuedConnection);
    connect(m_source.get(), &TraySource::ready, &m_ask, qOverload<>(&QTimer::start), Qt::QueuedConnection);
    m_source->start();
    m_check.start();
    // The monitor replaces the taskbar of Explorer, so stop it before the bars are deleted
    connect(qApp, &QCoreApplication::aboutToQuit, this, &TrayIcons::stopListening);
}

void TrayIcons::stopListening()
{
    if (m_source == nullptr)
        return;
    m_source->stop();
    if (m_source->wait(LONGEST_EXIT)) {
        m_source.reset();
        return;
    }
    qWarning() << "Explorer doesn't answer, so YASB doesn't wait for it any longer";
    // Leaked on purpose: the thread is still running and uses it. Both end with the process.
    m_source.release();
}

const TrayIcon *TrayIcons::find(int id) const
{
    const auto found = std::ranges::find(m_icons, id, &TrayIcon::id);
    return found != m_icons.end() ? &*found : nullptr;
}

void TrayIcons::receive(const TrayMessage &message)
{
    auto icon = m_icons.end();
    if (!message.guid.isNull())
        icon = std::ranges::find(m_icons, message.guid, [](const TrayIcon &icon) { return icon.data.guid; });
    if (icon == m_icons.end())
        icon = std::ranges::find_if(m_icons, [&message](const TrayIcon &icon) {
            return icon.data.window == message.window && icon.data.number == message.number;
        });
    if (message.kind == NIM_DELETE) {
        if (icon != m_icons.end())
            remove(icon - m_icons.begin());
        return;
    }
    if (icon == m_icons.end())
        icon = m_icons.insert(m_icons.size(), TrayIcon{.id = ++m_lastId});
    icon->merge(message);
    if ((message.flags & NIF_ICON) != 0) {
        const QMutexLocker lock(&imagesMutex);
        images.insert(icon->id, icon->data.image);
    }
    emit changed(icon->id);
}

void TrayIcons::remove(qsizetype index)
{
    const int id = m_icons.takeAt(index).id;
    {
        const QMutexLocker lock(&imagesMutex);
        images.remove(id);
    }
    emit removed(id);
}

void TrayIcons::removeClosed()
{
    // Remove icons of apps that were closed without removing them
    for (qsizetype index = m_icons.size() - 1; index >= 0; --index) {
        if (!IsWindow(m_icons[index].data.window))
            remove(index);
    }
}

void TrayIcons::askApps()
{
    // The bars of YASB receive this message as well
    AppBars::instance()->ignoreTaskbarCreated();
    SendNotifyMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
}

QImage TrayIconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    QImage image;
    {
        const QMutexLocker lock(&imagesMutex);
        image = images.value(id.section(u'/', 0, 0).toInt());
    }
    if (image.isNull()) {
        image = QImage(16, 16, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
    }
    if (size != nullptr)
        *size = image.size();
    return requestedSize.isEmpty() ? image
                                   : icons::scaled(image, image.size().scaled(requestedSize, Qt::KeepAspectRatio));
}
