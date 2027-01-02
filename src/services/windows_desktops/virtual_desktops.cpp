#include "services/windows_desktops/virtual_desktops.h"

#include <QDebug>
#include <QDir>

namespace {

QString pathOf(const QUrl &image)
{
    return QDir::toNativeSeparators(image.toLocalFile());
}

} // namespace

VirtualDesktops::VirtualDesktops(QObject *parent)
    : VirtualDesktops(DesktopsService::shared(), parent)
{
}

VirtualDesktops::VirtualDesktops(std::shared_ptr<DesktopsService> service, QObject *parent)
    : QObject(parent)
    , m_service(std::move(service))
{
    read();
    connect(m_service.get(), &DesktopsService::changed, this, [this] {
        read();
        emit desktopsChanged();
    });
    // The menu is opened with the last known state of the window. Update it when a newer one arrives.
    connect(m_service.get(), &DesktopsService::frontChanged, this, [this] {
        if (m_front.window != nullptr && m_front.window == m_service->front().window) {
            m_front = m_service->front();
            emit foregroundChanged();
        }
    });
}

void VirtualDesktops::read()
{
    m_desktops.clear();
    for (const win::VirtualDesktop &desktop : m_service->state().desktops) {
        m_desktops.append(QVariantMap{{u"number"_s, int(m_desktops.size()) + 1},
                                      {u"name"_s, desktop.name},
                                      {u"populated"_s, desktop.hasWindows}});
    }
}

std::optional<QUuid> VirtualDesktops::find(int number, const QString &what) const
{
    const QList<win::VirtualDesktop> &desktops = m_service->state().desktops;
    if (number >= 1 && number <= desktops.size())
        return desktops[number - 1].id;
    qWarning().noquote() << u"There is no desktop %1 to %2"_s.arg(number).arg(what);
    return std::nullopt;
}

void VirtualDesktops::readForeground()
{
    const HWND window = m_service->windowInFront();
    const DesktopsService::Front &known = m_service->front();
    m_front = window != nullptr && known.window == window ? known : DesktopsService::Front{.window = window};
    emit foregroundChanged();
    // The window may have been pinned or unpinned in Task View, so check it again
    m_service->readFront();
}

void VirtualDesktops::switchTo(int number)
{
    if (const auto id = find(number, u"switch to"_s)) {
        m_service->request(u"switch to desktop %1"_s.arg(number),
                           [id = *id](win::VirtualDesktops &desktops) { desktops.switchTo(id); });
    }
}

void VirtualDesktops::step(int offset)
{
    const int count = int(m_desktops.size());
    if (count > 0 && current() > 0)
        switchTo(((current() - 1 + offset) % count + count) % count + 1);
}

void VirtualDesktops::create()
{
    m_service->request(u"create a desktop"_s, [](win::VirtualDesktops &desktops) { desktops.create(); });
}

void VirtualDesktops::remove(int number)
{
    // The last desktop can't be removed
    if (m_desktops.size() < 2)
        return;
    const int gone = number != 0 ? number : current();
    const auto id = find(gone, u"delete"_s);
    if (!id)
        return;
    // Use the previous desktop, like Task View
    const QUuid other = m_service->state().desktops[gone > 1 ? gone - 2 : gone].id;
    m_service->request(u"delete desktop %1"_s.arg(gone),
                       [id = *id, other](win::VirtualDesktops &desktops) { desktops.remove(id, other); });
}

void VirtualDesktops::rename(int number, const QString &name)
{
    if (const auto id = find(number, u"rename"_s)) {
        m_service->request(
            u"rename desktop %1"_s.arg(number),
            [id = *id, name = name.trimmed()](win::VirtualDesktops &desktops) { desktops.rename(id, name); });
    }
}

void VirtualDesktops::moveWindowTo(int number)
{
    move(m_front.window, number);
}

void VirtualDesktops::moveFrontWindowTo(int number)
{
    move(m_service->windowInFront(), number);
}

void VirtualDesktops::move(HWND window, int number)
{
    if (window == nullptr)
        return;
    if (const auto id = find(number, u"move a window to"_s)) {
        m_service->request(u"move a window to desktop %1"_s.arg(number),
                           [window, id = *id](win::VirtualDesktops &desktops) {
                               // Ignore menus and other windows that aren't shown in Alt+Tab
                               if (desktops.pinned(window))
                                   desktops.move(window, id);
                           });
    }
}

void VirtualDesktops::toggleWindowPin()
{
    if (m_front.window == nullptr)
        return;
    m_service->request(u"pin a window"_s, [window = m_front.window](win::VirtualDesktops &desktops) {
        if (const auto pinned = desktops.pinned(window))
            desktops.pinWindow(window, !pinned->window);
    });
}

void VirtualDesktops::toggleAppPin()
{
    if (m_front.window == nullptr)
        return;
    m_service->request(u"pin an app"_s, [window = m_front.window](win::VirtualDesktops &desktops) {
        if (const auto pinned = desktops.pinned(window))
            desktops.pinApp(window, !pinned->app);
    });
}

void VirtualDesktops::setWallpaper(int number, const QUrl &image)
{
    if (const auto id = find(number, u"set the wallpaper of"_s)) {
        m_service->request(
            u"set the wallpaper of desktop %1"_s.arg(number),
            [id = *id, path = pathOf(image)](win::VirtualDesktops &desktops) { desktops.setWallpaper(id, path); });
    }
}

void VirtualDesktops::setWallpaperAll(const QUrl &image)
{
    m_service->request(u"set the wallpaper of every desktop"_s,
                       [path = pathOf(image)](win::VirtualDesktops &desktops) { desktops.setWallpaperOfAll(path); });
}
