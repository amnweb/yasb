#include "addons/repository.h"

#include "core/files.h"
#include "core/paths.h"
#include "core/settings.h"

#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

using namespace std::chrono_literals;

namespace {

const QString MIRROR = QString::fromLatin1(settings::ADDONS_MIRROR);

QString rawUrl()
{
    return QString::fromLatin1(settings::ADDONS_URL)
               .replace(u"https://github.com/"_s, u"https://raw.githubusercontent.com/"_s)
           + u"/main"_s;
}

QJsonObject objectIn(const QByteArray &data, const QString &what)
{
    const QJsonDocument document = QJsonDocument::fromJson(data);
    if (!document.isObject())
        throw background::Failure{u"%1 can't be read"_s.arg(what)};
    return document.object();
}

// The reason why something is disabled, or an empty string if it isn't
QString disabled(const QJsonObject &found)
{
    return found[u"disabled"_s].toString();
}

} // namespace

QString addons::repositoryName()
{
    return QString::fromLatin1(settings::ADDONS_URL).section(u'/', -1);
}

QString addons::disabledText()
{
    return u"disabled in "_s + repositoryName();
}

std::optional<int> addons::versionIn(const QJsonObject &data)
{
    const QJsonValue version = data[u"version"_s];
    const double number = version.toDouble(-1);
    return number >= 0 && number == int(number) ? std::optional(int(number)) : std::nullopt;
}

std::optional<addons::Type> addons::typeIn(const QJsonObject &data)
{
    return typeNamed(data[u"type"_s].toString());
}

addons::Repository::Repository(Web web)
    : m_web(std::move(web))
    , m_source(rawUrl())
{
}

QMap<QString, QJsonObject> addons::Repository::index()
{
    // If several threads need it, only the first one downloads it and the others wait here
    const std::lock_guard lock(m_mutex);
    if (std::holds_alternative<std::monostate>(m_index)) {
        try {
            m_index = readIndex();
        } catch (const background::Failure &failure) {
            m_index = background::Failure{failure.text};
        }
    }
    if (const auto *failure = std::get_if<background::Failure>(&m_index))
        throw *failure;
    return std::get<Index>(m_index);
}

addons::Repository::Index addons::Repository::readIndex()
{
    const Source found = findFile(u"index.json"_s);
    m_source = found.url;
    const QJsonObject data = objectIn(found.data, u"index.json"_s);
    if (const QString reason = disabled(data); !reason.isEmpty())
        throw background::Failure{u"every addon is %1 for now: %2"_s.arg(disabledText(), reason)};
    if (!data[u"addons"_s].isArray())
        throw background::Failure{u"index.json has no addons"_s};
    Index index;
    for (const QJsonValue &entry : data[u"addons"_s].toArray())
        index.insert(entry[u"id"_s].toString().toLower(), entry.toObject());
    return index;
}

void addons::Repository::forget()
{
    const std::lock_guard lock(m_mutex);
    m_index = {};
}

QString addons::Repository::source()
{
    const std::lock_guard lock(m_mutex);
    return m_source;
}

QByteArray addons::Repository::file(const QString &path)
{
    return findFile(path).data;
}

addons::Repository::Source addons::Repository::findFile(const QString &path) const
{
    const QString raw = rawUrl();
    try {
        return {raw, download(raw + u'/' + path)};
    } catch (const background::Failure &failure) {
        const QByteArray data = download(MIRROR + u'/' + path);
        qInfo().noquote() << u"Could not read %1 from GitHub (%2), read it from YASB's copy"_s.arg(path, failure.text);
        return {MIRROR, data};
    }
}

QByteArray addons::Repository::kept(const QString &url, const QString &file, std::chrono::seconds age,
                                    const std::function<void(const QByteArray &)> &check) const
{
    const QString saved = paths::appData(file);
    const QFileInfo info(saved);
    if (info.exists() && info.lastModified().secsTo(QDateTime::currentDateTime()) < age.count())
        return files::read(saved);
    QByteArray data;
    try {
        data = download(url);
        check(data);
    } catch (const background::Failure &failure) {
        qInfo().noquote() << u"Could not read %1 (%2), using the copy kept of it"_s.arg(url, failure.text);
        return files::read(saved);
    }
    try {
        files::write(saved, data);
    } catch (const background::Failure &failure) {
        qWarning().noquote() << "Could not keep a copy -" << failure.text;
    }
    return data;
}

QHash<QString, addons::Popularity> addons::Repository::popularity() const
{
    const auto addonsIn = [](const QByteArray &data) {
        const QJsonObject summary = objectIn(data, u"summary.json"_s);
        if (!summary[u"addons"_s].isObject())
            throw background::Failure{u"summary.json has no addons"_s};
        return summary[u"addons"_s].toObject();
    };
    const QJsonObject counts = addonsIn(kept(MIRROR + u"/summary.json"_s, u"addons/summary.json"_s, 12h, addonsIn));
    QHash<QString, Popularity> popular;
    for (auto addon = counts.begin(); addon != counts.end(); ++addon) {
        popular.insert(addon.key(), {.week = addon.value()[u"last_7_days"_s].toInt(),
                                     .month = addon.value()[u"last_30_days"_s].toInt()});
    }
    return popular;
}

QJsonObject addons::Repository::statistics() const
{
    const auto check = [](const QByteArray &data) {
        const QJsonObject stats = objectIn(data, u"stats.json"_s);
        if (!stats[u"updated"_s].isString() || !stats[u"addons"_s].isObject())
            throw background::Failure{u"stats.json has no addons"_s};
    };
    return objectIn(kept(MIRROR + u"/stats.json"_s, u"addons/stats.json"_s, 12h, check), u"stats.json"_s);
}

QString addons::Repository::avatar(const QString &author) const
{
    static const QRegularExpression login(u"\\A[A-Za-z0-9-]{1,39}\\z"_s);
    if (!login.match(author).hasMatch())
        throw background::Failure{u"%1 is not a name on GitHub"_s.arg(author)};
    // Older versions of Windows open a device instead of a file for names like nul.png, so the file name has a prefix
    const QString file = u"addons/avatars/github-%1.png"_s.arg(author);
    kept(u"https://github.com/%1.png?size=168"_s.arg(author), file, 7 * 24h, [](const QByteArray &) {});
    return paths::appData(file);
}

QString addons::Repository::folderOf(const QJsonObject &entry)
{
    const QString id = entry[u"id"_s].toString();
    return u"%1s/%2/%3"_s.arg(entry[u"type"_s].toString(), id.section(u'.', 0, 0), id.section(u'.', 1));
}

QList<QJsonObject> addons::Repository::enabledVersions(const QJsonObject &entry)
{
    QList<QJsonObject> versions;
    if (!disabled(entry).isEmpty())
        return versions;
    for (const QJsonValue &version : entry[u"versions"_s].toArray()) {
        if (disabled(version.toObject()).isEmpty())
            versions.append(version.toObject());
    }
    return versions;
}

QJsonObject addons::Repository::release(const QJsonObject &entry, std::optional<int> number)
{
    if (const QString reason = disabled(entry); !reason.isEmpty())
        throw background::Failure{u"%1: %2"_s.arg(disabledText(), reason)};
    const QList<QJsonObject> enabled = enabledVersions(entry);
    if (!number) {
        if (enabled.isEmpty())
            throw background::Failure{u"every version is "_s + disabledText()};
        return *std::ranges::max_element(enabled, {}, versionIn);
    }
    for (const QJsonValue &version : entry[u"versions"_s].toArray()) {
        const QJsonObject found = version.toObject();
        if (versionIn(found) != number)
            continue;
        if (const QString reason = disabled(found); !reason.isEmpty())
            throw background::Failure{u"v%1 is %2: %3"_s.arg(*number).arg(disabledText(), reason)};
        return found;
    }
    QStringList numbers;
    for (const QJsonObject &version : enabled)
        numbers.append(QString::number(versionIn(version).value_or(0)));
    throw background::Failure{u"no v%1, versions: %2"_s.arg(*number).arg(numbers.join(u", "_s))};
}
