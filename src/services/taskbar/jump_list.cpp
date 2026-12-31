#include "services/taskbar/jump_list.h"

#include "icons/icon_source.h"
#include "services/windows/app_id.h"
#include "win/shell/shell.h"
#include "win/text.h"
#include "win/windows.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>

#include <shlobj_core.h>
#include <winrt/base.h>

namespace {

constexpr int MAX_FOLDERS = 10;
constexpr int MAX_PROFILES = 20;

QVariantMap item(const QString &kind, const QString &text, const QString &target, const QString &arguments = {})
{
    return {{u"kind"_s, kind}, {u"text"_s, text}, {u"target"_s, target}, {u"arguments"_s, arguments}};
}

QString nameOf(IShellItem *item, SIGDN form)
{
    wchar_t *text = nullptr;
    return SUCCEEDED(item->GetDisplayName(form, &text)) ? win::takeText(text) : QString();
}

// The pinned and frequently used folders of Quick Access, and the Recycle Bin if it is listed there
QVariantList explorerItems(int iconRevision)
{
    const auto withIcon = [iconRevision](QVariantMap item, const QString &path) {
        item.insert(u"icon"_s, IconSource::file(path).url(iconRevision));
        return item;
    };
    QVariantList items;
    winrt::com_ptr<IShellItem> quickAccess;
    winrt::com_ptr<IEnumShellItems> children;
    if (FAILED(SHCreateItemFromParsingName(L"shell:::{679F85CB-0220-4080-B29B-5540CC05AAB6}", nullptr,
                                           IID_PPV_ARGS(quickAccess.put())))
        || FAILED(quickAccess->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(children.put())))) {
        qWarning() << "Could not read Quick Access";
    } else {
        winrt::com_ptr<IShellItem> child;
        while (items.size() < MAX_FOLDERS && children->Next(1, child.put(), nullptr) == S_OK) {
            const winrt::com_ptr<IShellItem> folder = std::exchange(child, nullptr);
            const QString path = nameOf(folder.get(), SIGDN_DESKTOPABSOLUTEPARSING);
            if (QFileInfo(path).isDir() || path.contains(RECYCLE_BIN_CLSID, Qt::CaseInsensitive))
                items.append(withIcon(
                    item(u"folder"_s, nameOf(folder.get(), SIGDN_NORMALDISPLAY), AppId::ofFolder(path)), path));
        }
    }
    items.append(
        withIcon(item(u"explorer"_s, u"File Explorer"_s, u"explorer:::{20D04FE0-3AEA-1069-A2D8-08002B30309D}"_s),
                 qEnvironmentVariable("SystemRoot", u"C:\\Windows"_s) + u"\\explorer.exe"_s));
    return items;
}

// Adds the icon of a Windows Terminal profile: an image, or a text such as an emoji. The built-in images of Terminal
// can't be read.
void addIcon(QVariantMap &item, const QString &setting, const QDir &settingsFolder)
{
    const QString value = win::expandEnvironment(setting.trimmed());
    if (value.isEmpty())
        return;
    static const QRegularExpression absolute(uR"(^(?:[A-Za-z]:[\\/]|\\\\))"_s);
    const QUrl url(value);
    QString path;
    if (absolute.match(value).hasMatch()) {
        path = value;
    } else if (url.isLocalFile()) {
        path = url.toLocalFile();
    } else if (url.scheme() == u"ms-appdata"_s) {
        const QString place = url.path().section(u'/', 0, 0, QString::SectionSkipEmpty).toLower();
        const QString file = url.path().section(u'/', 1, -1, QString::SectionSkipEmpty);
        if (place == u"local"_s && !file.isEmpty())
            path = settingsFolder.filePath(file);
        else if (place == u"roaming"_s && !file.isEmpty() && settingsFolder.dirName() == u"LocalState"_s)
            path = settingsFolder.filePath(u"../RoamingState/"_s + file);
    } else if (url.scheme().isEmpty() && !QFileInfo(value).suffix().isEmpty()) {
        path = settingsFolder.filePath(value);
    } else if (url.scheme().isEmpty() && std::ranges::any_of(value.toUcs4(), [](char32_t letter) {
                   // U+20E3 turns the previous character into a keycap emoji
                   return QChar::category(letter) == QChar::Symbol_Other || letter == 0x20E3;
               })) {
        item.insert(u"iconText"_s, value);
    }
    if (!path.isEmpty())
        item.insert(u"icon"_s, QUrl::fromLocalFile(QDir::cleanPath(path)).toString());
}

QVariantList terminalItems(const QString &appId)
{
    const QDir local(qEnvironmentVariable("LOCALAPPDATA"));
    const bool preview = appId.contains(u"WindowsTerminalPreview"_s, Qt::CaseInsensitive);
    // If it wasn't installed as a package, the settings are in a different folder
    QFile file(
        local.filePath(appId.startsWith(u"path:"_s)
                           ? u"Microsoft/Windows Terminal/settings.json"_s
                           : u"Packages/Microsoft.WindowsTerminal%1_8wekyb3d8bbwe/LocalState/settings.json"_s.arg(
                                 preview ? u"Preview"_s : QString())));
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning().noquote() << "Could not read the profiles of Windows Terminal:" << file.errorString();
        return {};
    }
    QString text = QString::fromUtf8(file.readAll());
    if (text.startsWith(QChar::ByteOrderMark))
        text.remove(0, 1);
    // Windows Terminal allows comments and trailing commas. The first group skips quoted text.
    static const QRegularExpression comments(uR"re(("(?:\\.|[^"\\])*")|//[^\r\n]*|/\*.*?\*/)re"_s,
                                             QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression commas(uR"re(("(?:\\.|[^"\\])*")|,(?=\s*[\]}]))re"_s,
                                           QRegularExpression::DotMatchesEverythingOption);
    text.replace(comments, u"\\1"_s).replace(commas, u"\\1"_s);
    QJsonParseError error;
    const QJsonObject profiles = QJsonDocument::fromJson(text.toUtf8(), &error).object()[u"profiles"_s].toObject();
    if (error.error != QJsonParseError::NoError)
        qWarning().noquote() << "Could not read the profiles of Windows Terminal:" << error.errorString();

    const QJsonValue defaultIcon = profiles[u"defaults"_s][u"icon"_s];
    QVariantList items;
    for (const QJsonValue &value : profiles[u"list"_s].toArray()) {
        const QJsonObject profile = value.toObject();
        const QString id = profile[u"guid"_s].toString();
        if (id.isEmpty() || profile[u"hidden"_s].toBool() || items.size() == MAX_PROFILES)
            continue;
        QVariantMap entry = item(u"profile"_s, profile[u"name"_s].toString(), appId, u"-p "_s + id);
        addIcon(entry, (profile.contains(u"icon"_s) ? profile[u"icon"_s] : defaultIcon).toString(),
                QFileInfo(file).dir());
        items.append(entry);
    }
    return items;
}

QVariantList itemsOf(const QString &appId, int iconRevision)
{
    const auto has = [&appId](const QString &name) { return appId.contains(name, Qt::CaseInsensitive); };
    const AppId app = AppId::parse(appId);
    if (app.kind == AppId::Folder || has(u"explorer.exe"_s))
        return explorerItems(iconRevision);
    if (has(u"chrome"_s))
        return {item(u"window"_s, u"New window"_s, appId),
                item(u"private"_s, u"New Incognito window"_s, appId, u"--incognito"_s)};
    if (has(u"msedge"_s))
        return {item(u"window"_s, u"New window"_s, appId),
                item(u"private"_s, u"New InPrivate window"_s, appId, u"--inprivate"_s)};
    // Firefox and Zen, and their IDs if they are installed in the default folder
    if (has(u"firefox.exe"_s) || has(u"zen.exe"_s) || has(u"308046B0AF4A39CB"_s) || has(u"F0DC299D809B9700"_s)) {
        if (app.kind == AppId::App)
            return {item(u"window"_s, u"New window"_s, appId),
                    item(u"private"_s, u"New private window"_s, appId + u";PrivateBrowsingAUMID"_s)};
        return {item(u"window"_s, u"New window"_s, appId, u"-new-window"_s),
                item(u"private"_s, u"New private window"_s, appId, u"-private-window"_s)};
    }
    if (has(u"code.exe"_s) || has(u"code - insiders.exe"_s))
        return {item(u"window"_s, u"New window"_s, appId, u"-n"_s)};
    if (has(u"windowsterminal"_s))
        return terminalItems(appId);
    return {};
}

} // namespace

JumpList JumpList::read(const QString &appId, const std::optional<OpenWindow> &window, int iconRevision)
{
    return {window ? appName(*window) : QString(), itemsOf(appId, iconRevision)};
}

QVariantList JumpList::ofRecycleBin(qint64 items, qint64 bytes)
{
    return {QVariantMap{{u"kind"_s, u"recycleBin"_s}, {u"items"_s, int(items)}, {u"bytes"_s, bytes}}};
}
