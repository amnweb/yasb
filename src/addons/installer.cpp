#include "addons/installer.h"

#include "addons/addon_settings.h"
#include "addons/settings_copy.h"
#include "config/widget_files.h"
#include "core/files.h"
#include "core/paths.h"
#include "core/settings.h"
#include "core/zip_file.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTemporaryDir>

using background::Failure;

namespace {

const QString GITHUB = u"https://github.com/"_s;
const QString MANIFEST = u"manifest.json"_s;
const QString FILES_LIST = u".install.json"_s;

QString text(const QJsonObject &data, const QString &name)
{
    return data[name].toVariant().toString();
}

QString idOf(const QJsonObject &manifest)
{
    return text(manifest, u"id"_s);
}

bool isNamespaced(const QJsonObject &manifest)
{
    return idOf(manifest).contains(u'.');
}

bool isAddonId(const QString &id)
{
    static const QRegularExpression expression(u"^[a-z0-9-]+\\.[a-z][a-z0-9]*$"_s);
    return expression.match(id).hasMatch();
}

// One line without control characters, which could rewrite what a terminal shows
bool isPlainText(const QJsonValue &value)
{
    return value.isString() && std::ranges::all_of(value.toString().toUcs4(), [](uint letter) {
               return letter == ' ' || (QChar::isPrint(letter) && !QChar::isSpace(letter));
           });
}

QString folderOfType(addons::Type type)
{
    return u"%1/%2s"_s.arg(paths::configDir(), addons::nameOf(type));
}

// The ID of the installed config, or an empty string if the user has their own
QString configId()
{
    const auto manifest = addons::manifestIn(paths::configDir());
    const QString id = manifest ? idOf(*manifest) : QString();
    return isAddonId(id) ? id : QString();
}

bool isFromKnownSource(const QString &folder)
{
    const QString name = QFileInfo(folder).fileName();
    const auto manifest = addons::manifestIn(folder);
    // A copy under another name belongs to the user, and an update would overwrite it
    if (!manifest || name.compare(idOf(*manifest), Qt::CaseInsensitive) != 0)
        return false;
    return QFileInfo(folder + u'/' + FILES_LIST).isFile() || !widgets::builtinManifest(name).isEmpty();
}

QJsonObject fingerprints(const QString &folder)
{
    QJsonObject prints;
    for (const QString &file : files::in(folder)) {
        if (QFileInfo(file).fileName() != FILES_LIST) {
            const QByteArray data = files::read(folder + u'/' + file);
            prints[file] = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        }
    }
    return prints;
}

// Replaces the content of the folder with files. If that fails, it throws and leaves the folder unchanged.
void replaceFolder(const QString &folder, const QMap<QString, QByteArray> &files, bool withList)
{
    const QFileInfo info(folder);
    QDir().mkpath(info.path());
    // Next to the folder, because folders can only be moved within a drive
    QTemporaryDir aside(info.path() + u"/.yasb-XXXXXX"_s);
    if (!aside.isValid())
        throw Failure{aside.errorString()};
    // The folder can be a link, and Qt's auto-remove would delete what it points to
    aside.setAutoRemove(false);
    const auto clean = qScopeGuard([&] { files::remove(aside.path()); });
    const QString old = aside.filePath(u"old"_s);
    const bool existed = info.exists();
    if (existed)
        files::move(folder, old);
    try {
        for (auto file = files.begin(); file != files.end(); ++file)
            files::write(folder + u'/' + file.key(), file.value());
        if (withList)
            addons::writeFilesList(folder);
    } catch (const Failure &) {
        files::remove(folder);
        if (existed)
            files::move(old, folder);
        throw;
    }
}

QJsonObject builtinManifest(const QString &widget)
{
    return QJsonObject::fromVariantMap(widgets::builtinManifest(widget));
}

QString builtinFolder(const QString &widget)
{
    return u"%1/Yasb/Widgets/%2"_s.arg(paths::qmlModulesDir(), widget);
}

} // namespace

QString addons::cleanLink(const QString &link)
{
    QString clean = link.trimmed();
    if (clean.endsWith(u'/'))
        clean.chop(1);
    if (clean.endsWith(".git"_L1))
        clean.chop(4);
    return clean;
}

QString addons::folderFor(const QString &id, Type type)
{
    return type == Type::Config ? paths::configDir() : folderOfType(type) + u'/' + id;
}

std::optional<QJsonObject> addons::manifestIn(const QString &folder)
{
    try {
        return widgets::folderManifest(folder);
    } catch (const QString &) {
        return std::nullopt;
    }
}

QList<addons::Installed> addons::installed()
{
    QList<Installed> found;
    if (const QString id = configId(); !id.isEmpty())
        found.append({id, Type::Config, paths::configDir()});
    for (const Type type : {Type::Widget, Type::Theme, Type::Layout}) {
        const QDir folder(folderOfType(type));
        for (const QString &name :
             folder.entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
            const QString path = folder.filePath(name);
            if (QFileInfo(path + u'/' + widgets::fileName(name)).isFile() && isFromKnownSource(path))
                found.append({name, type, path});
        }
    }
    return found;
}

QString addons::titleOf(const QString &folder, const std::optional<QJsonObject> &manifest)
{
    const QString title = manifest ? text(*manifest, u"title"_s) : QString();
    return title.isEmpty() ? QFileInfo(folder).fileName() : title;
}

QString addons::sourceOf(const std::optional<QJsonObject> &manifest)
{
    if (!manifest)
        return u"custom"_s;
    if (manifest->contains(u"source"_s)) {
        const QString source = text(*manifest, u"source"_s);
        return source.startsWith(GITHUB) ? source.sliced(GITHUB.size()) : source;
    }
    return isNamespaced(*manifest) ? repositoryName() : u"YASB"_s;
}

void addons::writeFilesList(const QString &folder)
{
    files::write(folder + u'/' + FILES_LIST, QJsonDocument(fingerprints(folder)).toJson());
}

bool addons::isChanged(const QString &folder)
{
    try {
        const QJsonDocument saved = QJsonDocument::fromJson(files::read(folder + u'/' + FILES_LIST));
        return saved.isObject() && saved.object() != fingerprints(folder);
    } catch (const Failure &) {
        return false;
    }
}

addons::Installer::Installer(Web web, BarProcess bar)
    : m_repository(std::move(web))
    , m_bar(std::move(bar))
{
}

void addons::Installer::count(const QString &id, int version, bool isUpdate)
{
    if (!Settings::load().countInstalls)
        return;
    const QByteArray body = QJsonDocument(QJsonObject{{u"id"_s, id},
                                                      {u"version"_s, version},
                                                      {u"kind"_s, isUpdate ? u"update"_s : u"install"_s}})
                                .toJson(QJsonDocument::Compact);
    m_counting.start([this, id, body] {
        try {
            m_repository.post(QString::fromLatin1(settings::ADDONS_MIRROR) + u"/installs"_s, body);
        } catch (const Failure &failure) {
            qInfo().noquote() << u"Could not count the install of %1: %2"_s.arg(id, failure.text);
        }
    });
}

QString addons::Installer::installRelease(const QJsonObject &entry, const QJsonObject &release)
{
    const QString id = idOf(entry);
    const std::optional<Type> type = typeIn(entry);
    if (!type)
        throw Failure{u"this version of YASB can't install the type %1"_s.arg(text(entry, u"type"_s))};
    const int version = versionIn(release).value_or(0);
    const QByteArray data = m_repository.file(
        u"%1/%2/%3.zip"_s.arg(Repository::folderOf(entry)).arg(version).arg(id.section(u'.', 1)));
    if (QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex())
        != text(release, u"sha256"_s))
        throw Failure{u"the download of v%1 does not match its sha256 in index.json"_s.arg(version)};
    const QMap<QString, QByteArray> files = zip::read(data);

    const QString folder = folderFor(id, *type);
    QString backup, before;
    if (type == Type::Config) {
        before = configId();
        backup = replaceConfig(files, before.isEmpty() ? u"mine"_s : before, m_bar);
    } else {
        const auto manifest = manifestIn(folder);
        before = manifest ? idOf(*manifest) : QString();
        replaceFolder(folder, files, true);
    }
    count(id, version, before.compare(id, Qt::CaseInsensitive) == 0);
    return backup;
}

QString addons::Installer::installLink(const QString &link, const QJsonObject &manifest)
{
    const QMap<QString, QByteArray> archive = zip::read(m_repository.download(link + u"/archive/HEAD.zip"_s));
    QMap<QString, QByteArray> files;
    QStringList programs, names;
    for (auto file = archive.begin(); file != archive.end(); ++file) {
        // In GitHub's archives, all files are inside a folder named after the repository
        const QString path = file.key().section(u'/', 1);
        if (path.isEmpty() || path.startsWith(u'.') || path.contains("/."_L1))
            continue;
        files.insert(path, file.value());
        names.append(path.toLower());
        if (names.last().endsWith(".exe"_L1) || names.last().endsWith(".dll"_L1))
            programs.append(path);
    }
    if (QJsonDocument::fromJson(files.value(MANIFEST)).object() != manifest)
        throw Failure{u"the repository has just changed, try again in a few minutes"_s};
    if (!programs.isEmpty())
        throw Failure{u"addons can't include .exe or .dll files: %1"_s.arg(programs.join(u", "_s))};
    const Type type = typeIn(manifest).value();
    const bool isConfig = type == Type::Config;
    const QString main = isConfig ? QFileInfo(paths::configFile()).fileName() : widgets::fileName(idOf(manifest));
    if (!names.contains(main.toLower()))
        throw Failure{u"it has no "_s + main};

    QJsonObject own = manifest;
    own[u"source"_s] = link;
    files[MANIFEST] = QJsonDocument(own).toJson();
    if (isConfig) {
        const QString before = configId();
        return replaceConfig(files, before.isEmpty() ? u"mine"_s : before, m_bar);
    }
    replaceFolder(folderFor(idOf(manifest), type), files, true);
    return {};
}

QString addons::Installer::copyBuiltin(const QString &widget, const std::optional<QString> &settings)
{
    QMap<QString, QByteArray> files;
    if (settings) {
        files.insert(widget + u".qml"_s, settings->toUtf8());
    } else {
        for (const QString &file : files::in(builtinFolder(widget))) {
            // Qt's build writes a qmldir into every folder, which is only for YASB's own module
            if (file != "qmldir"_L1)
                files.insert(file, files::read(builtinFolder(widget) + u'/' + file));
        }
    }
    files.insert(MANIFEST, QJsonDocument(builtinManifest(widget)).toJson());
    const QString folder = folderFor(widget, Type::Widget);
    replaceFolder(folder, files, false);
    return folder;
}

QJsonObject addons::Installer::linkManifest(const QString &link) const
{
    static const QRegularExpression repository(u"^https://github\\.com/([A-Za-z0-9-]+)/[\\w.-]+$"_s);
    const QRegularExpressionMatch match = repository.match(link);
    if (!match.hasMatch())
        throw Failure{u"only GitHub repositories work, such as %1amnweb/clock"_s.arg(GITHUB)};
    QByteArray data;
    try {
        data = m_repository.download(
            u"https://raw.githubusercontent.com/%1/HEAD/%2"_s.arg(link.sliced(GITHUB.size()), MANIFEST));
    } catch (const DownloadError &error) {
        if (error.status != 404)
            throw;
        throw Failure{u"it has no %1, or is private"_s.arg(MANIFEST)};
    }
    const QJsonDocument document = QJsonDocument::fromJson(data);
    if (!document.isObject())
        throw Failure{MANIFEST + u" is not a JSON object"_s};
    const QJsonObject manifest = document.object();
    const QString owner = match.captured(1).toLower(), id = idOf(manifest);
    if (!isAddonId(id) || id.section(u'.', 0, 0) != owner)
        throw Failure{u"the id in %1 must be %2.<name>, in lower case"_s.arg(MANIFEST, owner)};
    if (!typeIn(manifest))
        throw Failure{u"the type in %1 must be widget, theme, layout or config"_s.arg(MANIFEST)};
    if (!isPlainText(manifest[u"title"_s]) || !isPlainText(manifest[u"description"_s]))
        throw Failure{u"the title and description in %1 must be text on one line"_s.arg(MANIFEST)};
    if (!versionIn(manifest))
        throw Failure{u"the version in %1 must be a whole number"_s.arg(MANIFEST)};
    return manifest;
}

void addons::Installer::checkNotOfficial(const QJsonObject &manifest)
{
    if (m_repository.index().contains(idOf(manifest).toLower()))
        throw Failure{u"%1 is already an addon in %2. Install that one, or change the id in %3."_s.arg(
            idOf(manifest), repositoryName(), MANIFEST)};
}

addons::Newer addons::Installer::newer(const QString &folder, const QJsonObject &manifest)
{
    const std::optional<int> current = versionIn(manifest);
    const auto compared = [current](int version) { return current >= version ? Newer{} : Newer{version}; };
    if (manifest.contains(u"source"_s)) {
        const QString source = text(manifest, u"source"_s);
        const QJsonObject theirs = linkManifest(source);
        if (theirs[u"id"_s] != manifest[u"id"_s] || theirs[u"type"_s] != manifest[u"type"_s])
            return {0, Newer::Skipped,
                    u"%1 now holds the %2 %3, skipped"_s.arg(source, text(theirs, u"type"_s), idOf(theirs))};
        return compared(*versionIn(theirs));
    }
    if (isNamespaced(manifest)) {
        const QMap<QString, QJsonObject> index = m_repository.index();
        const auto entry = index.constFind(idOf(manifest).toLower());
        if (entry == index.constEnd())
            return {0, Newer::Skipped, u"not in %1, skipped"_s.arg(repositoryName())};
        if (const QString reason = text(*entry, u"disabled"_s); !reason.isEmpty())
            return {0, Newer::Disabled, u"%1: %2"_s.arg(disabledText(), reason)};
        const Newer found = compared(versionIn(Repository::release(*entry)).value_or(0));
        if (found.version != 0)
            return found;
        // Updates never go back to an older version, so a disabled one stays until there is a newer one
        for (const QJsonValue &version : (*entry)[u"versions"_s].toArray()) {
            const QString reason = version[u"disabled"_s].toString();
            if (versionIn(version.toObject()) == current && !reason.isEmpty())
                return {0, Newer::Disabled, u"v%1 is %2: %3"_s.arg(*current).arg(disabledText(), reason)};
        }
        return found;
    }
    const QJsonObject builtin = builtinManifest(QFileInfo(folder).fileName());
    if (builtin.isEmpty())
        return {0, Newer::Skipped, u"not a YASB widget, skipped"_s};
    if (manifest[u"version"_s] == builtin[u"version"_s])
        return {};
    return {versionIn(builtin).value_or(0)};
}

QString addons::Updated::text() const
{
    if (version == 0)
        return why;
    const QString updated = u"updated to v%1"_s.arg(version);
    return removedSettings.isEmpty() ? updated
                                     : u"%1. Removed settings: %2"_s.arg(updated, removedSettings.join(u", "_s));
}

addons::Updated addons::Installer::update(const QString &folder, const QJsonObject &manifest)
{
    if (manifest.contains(u"source"_s)) {
        const QString source = text(manifest, u"source"_s);
        const QJsonObject theirs = linkManifest(source);
        const QString backup = installLink(source, theirs);
        return {.version = versionIn(theirs).value_or(0), .backup = backup};
    }
    if (isNamespaced(manifest)) {
        const QJsonObject entry = m_repository.index().value(idOf(manifest).toLower());
        const QJsonObject release = Repository::release(entry);
        const QString backup = installRelease(entry, release);
        return {.version = versionIn(release).value_or(0), .backup = backup};
    }
    const QString widget = QFileInfo(folder).fileName();
    const QJsonObject builtin = builtinManifest(widget);
    if (builtin.isEmpty())
        return {.why = u"not a YASB widget, skipped"_s};
    const QString id = idOf(builtin), file = folder + u'/' + widgets::fileName(widget);
    const auto copy = refreshCopy(id, QString::fromUtf8(files::read(file)),
                                  QString::fromUtf8(files::read(u"%1/%2.qml"_s.arg(builtinFolder(id), id))));
    if (!copy)
        return {.why = u"full copy of v%1, YASB has v%2. Use install %3 --full --force to replace it"_s.arg(
                    text(manifest, u"version"_s), text(builtin, u"version"_s), id)};
    files::write(file, copy->text.toUtf8());
    files::write(folder + u'/' + MANIFEST, QJsonDocument(builtin).toJson());
    return {.version = versionIn(builtin).value_or(0), .removedSettings = copy->dropped};
}

bool addons::Installer::hasKnownProblems(const QJsonObject &manifest)
{
    if (manifest.contains(u"source"_s) || !isNamespaced(manifest))
        return false;
    const QJsonObject entry = m_repository.index().value(idOf(manifest).toLower());
    for (const QJsonValue &version : entry[u"versions"_s].toArray()) {
        if (version[u"version"_s] == manifest[u"version"_s] && !version[u"issue"_s].isUndefined())
            return true;
    }
    return false;
}
