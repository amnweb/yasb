#include "icons/icon_loader.h"

#include "icons/extract.h"
#include "win/shell/shell.h"
#include "win/shell/shortcut.h"
#include "win/system/process.h"
#include "win/text.h"

#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QRegularExpression>
#include <QSettings>

#include <propsys.h>

#include <propkey.h>
#include <shellapi.h>
#include <shlobj_core.h>
#include <winrt/base.h>

namespace {

// The file and index of an icon. A negative index is a resource ID.
struct Location
{
    QString file;
    int index = 0;
};

const QString APPS_FOLDER = u"shell:AppsFolder\\"_s;

std::optional<Location> shortcutLocation(const QString &path)
{
    const auto shortcut = win::readShortcut(path);
    if (!shortcut || (shortcut->iconFile.isEmpty() && shortcut->target.isEmpty()))
        return std::nullopt;
    return shortcut->iconFile.isEmpty() ? Location{shortcut->target}
                                        : Location{shortcut->iconFile, shortcut->iconIndex};
}

// Reads the icon of an .msc file from its <Icon Index="..." File="..."> tag
std::optional<Location> consoleLocation(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    static const QRegularExpression tag(uR"(<Icon\s[^>]*>)"_s), name(uR"re(File="([^"]+)")re"_s),
        number(uR"re(Index="(-?\d+)")re"_s);
    const QString icon = tag.match(QString::fromUtf8(file.readAll())).captured();
    const QString iconFile = name.match(icon).captured(1);
    if (iconFile.isEmpty())
        return std::nullopt;
    return Location{win::expandEnvironment(iconFile), number.match(icon).captured(1).toInt()};
}

// The location of the icon Explorer shows for a shell item, for example a Control Panel item
std::optional<Location> shellItemLocation(const QString &path)
{
    PIDLIST_ABSOLUTE item = nullptr;
    if (FAILED(SHParseDisplayName(win::wide(path), nullptr, &item, 0, nullptr)))
        return std::nullopt;
    SHFILEINFOW info{};
    const bool found = SHGetFileInfoW(reinterpret_cast<const wchar_t *>(item), 0, &info, sizeof info,
                                      SHGFI_PIDL | SHGFI_ICONLOCATION)
                       != 0;
    CoTaskMemFree(item);
    if (!found || info.szDisplayName[0] == 0)
        return std::nullopt;
    return Location{win::expandEnvironment(QString::fromWCharArray(info.szDisplayName)), info.iIcon};
}

// The icon set in the shortcut of a desktop app, or the icon of the program it opens
std::optional<Location> desktopAppLocation(const QString &path)
{
    if (const auto location = shellItemLocation(path))
        return location;
    winrt::com_ptr<IPropertyStore> store;
    if (FAILED(SHGetPropertyStoreFromParsingName(win::wide(path), nullptr, GPS_DEFAULT, IID_PPV_ARGS(store.put()))))
        return std::nullopt;
    const QString target = win::textProperty(store.get(), PKEY_Link_TargetParsingPath);
    return target.isEmpty() ? std::nullopt : std::optional(Location{target});
}

Location locationOf(const QString &path)
{
    std::optional<Location> location;
    if (path.endsWith(u".lnk"_s, Qt::CaseInsensitive))
        location = shortcutLocation(path);
    else if (path.endsWith(u".msc"_s, Qt::CaseInsensitive))
        location = consoleLocation(path);
    else if (path.startsWith(APPS_FOLDER))
        location = desktopAppLocation(path);
    else if (path.startsWith(u"shell:::"_s) || path.startsWith(u"::"_s))
        location = shellItemLocation(path);
    return location.value_or(Location{path});
}

QImage fileIcon(const QString &path, int size)
{
    // The shell adds a frame to exe and ico icons without a 256 px image, so load these directly from the file
    if (const Location location = locationOf(path); QFileInfo(location.file).isFile()) {
        const QImage image = location.file.endsWith(u".ico"_s, Qt::CaseInsensitive)
                                 ? icons::fromIconFile(location.file, size)
                                 : icons::fromResources(location.file, location.index, size);
        if (!image.isNull())
            return image;
    }
    return icons::fromShell(path, size);
}

bool isPackaged(const QString &id)
{
    // Packaged apps have IDs like Family!App
    return id.contains(u'!');
}

// Packaged apps are looked up by ID, because their exe only has a generic icon. Other apps get the icon of their exe.
QImage programIcon(const QString &appId, const QString &path, int size)
{
    if (isPackaged(appId)) {
        if (const QImage image = icons::fromShell(APPS_FOLDER + appId, size); !image.isNull())
            return image;
    }
    return path.isEmpty() ? QImage() : fileIcon(path, size);
}

// The icon an app has registered for its notifications. Used for apps that aren't in the shell's list of apps.
QImage notificationIcon(const QString &appId, int size)
{
    for (const QString &root : {u"HKEY_CURRENT_USER"_s, u"HKEY_LOCAL_MACHINE"_s}) {
        const QSettings registration(root + u"\\Software\\Classes\\AppUserModelId\\"_s + appId,
                                     QSettings::NativeFormat);
        const QString path = registration.value(u"IconUri"_s).toString();
        // ms-resource:// and @{...} are references to a resource in a package, not files
        if (path.isEmpty() || path.contains(u"://"_s) || path.startsWith(u'@'))
            continue;
        const QImage image = QImage(win::expandEnvironment(path)).convertToFormat(QImage::Format_ARGB32);
        // Remove the transparent margin, because icons from the shell don't have one either
        const QRect drawing = icons::drawnArea(image);
        if (drawing.isEmpty())
            continue;
        const QImage scaled = icons::scaled(image.copy(drawing),
                                            drawing.size().scaled(size, size, Qt::KeepAspectRatio));
        QImage square(size, size, QImage::Format_ARGB32_Premultiplied);
        square.fill(Qt::transparent);
        QPainter(&square).drawImage((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
        return square;
    }
    return {};
}

LoadedIcon windowIcon(HWND window, int size)
{
    const auto own = icons::fromWindow(window);
    QImage image = own && own->width() >= size ? *own : QImage();
    if (image.isNull())
        image = programIcon(win::windowAppId(window), win::processPath(win::windowProcess(window)), size);
    if (image.isNull())
        image = icons::fromWindowClass(window);
    return {image, own.has_value()};
}

QImage processIcon(DWORD process, int size)
{
    const QImage image = programIcon(win::processAppId(process), win::processPath(process), size);
    if (!image.isNull())
        return image;
    // If YASB isn't allowed to open the process, ask one of its windows instead
    const HWND window = win::processWindow(process);
    return window != nullptr ? windowIcon(window, size).image : QImage();
}

} // namespace

LoadedIcon loadIcon(const IconSource &source, int size)
{
    LoadedIcon icon;
    switch (source.kind) {
    case IconSource::Window:
        icon = windowIcon(reinterpret_cast<HWND>(source.number), size);
        break;
    case IconSource::Process:
        icon.image = processIcon(DWORD(source.number), size);
        break;
    case IconSource::App:
        icon.image = isPackaged(source.text) ? icons::fromShell(APPS_FOLDER + source.text, size)
                                             : fileIcon(APPS_FOLDER + source.text, size);
        if (icon.image.isNull())
            icon.image = notificationIcon(source.text, size);
        break;
    case IconSource::File:
        icon.image = fileIcon(source.text, size);
        break;
    case IconSource::Stock:
        icon.image = icons::fromStock(int(source.number));
        break;
    }
    if (icon.image.isNull() && source.kind != IconSource::Stock)
        icon.image = icons::defaultApp();
    if (!icon.image.isNull())
        icon.image = icons::scaled(icon.image, QSize(size, size));
    return icon;
}
