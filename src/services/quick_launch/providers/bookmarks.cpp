#include "core/json_file.h"
#include "services/quick_launch/providers/providers.h"
#include "win/shell/shell.h"
#include "win/system/sqlite.h"

#include <QDateTime>
#include <QDir>
#include <QTemporaryDir>

namespace {

struct Bookmark
{
    QString title;
    QString url;
    QString folder;
    QString browser;
};

struct Browser
{
    QString name;
    // The folder that contains the profiles
    QString path;
    bool isFirefox = false;
};

QList<Browser> browsers()
{
    const QString local = qEnvironmentVariable("LOCALAPPDATA"), roaming = qEnvironmentVariable("APPDATA");
    return {
        {u"chrome"_s, local + u"/Google/Chrome/User Data"_s},
        {u"edge"_s, local + u"/Microsoft/Edge/User Data"_s},
        {u"brave"_s, local + u"/BraveSoftware/Brave-Browser/User Data"_s},
        {u"vivaldi"_s, local + u"/Vivaldi/User Data"_s},
        {u"chromium"_s, local + u"/Chromium/User Data"_s},
        {u"firefox"_s, roaming + u"/Mozilla/Firefox/Profiles"_s, true},
        {u"zen"_s, roaming + u"/zen/Profiles"_s, true},
    };
}

// Reads the bookmarks of a folder and its subfolders
void readFolder(const QJsonObject &node, const QString &path, QList<Bookmark> &bookmarks)
{
    if (node[u"type"].toString() == u"url") {
        bookmarks.append({node[u"name"].toString(), node[u"url"].toString(), path, {}});
        return;
    }
    const QString name = node[u"name"].toString();
    for (const QJsonValue &child : node[u"children"].toArray())
        readFolder(child.toObject(), path.isEmpty() ? name : path + u'/' + name, bookmarks);
}

QList<Bookmark> readChromium(const QString &file)
{
    QList<Bookmark> bookmarks;
    const QJsonObject roots = readJson(file)[u"roots"].toObject();
    for (const QString &root : {u"bookmark_bar"_s, u"other"_s, u"synced"_s})
        readFolder(roots[root].toObject(), {}, bookmarks);
    return bookmarks;
}

QList<Bookmark> readFirefox(const QString &file)
{
    // Firefox locks its database, so use a copy. The -wal file contains changes that haven't been written to the
    // database yet.
    const QTemporaryDir folder;
    const QString copy = folder.filePath(u"places.sqlite"_s);
    if (!QFile::copy(file, copy))
        throw std::runtime_error("it can't be copied");
    QFile::copy(file + u"-wal"_s, copy + u"-wal"_s);
    QList<Bookmark> bookmarks;
    const auto rows = win::querySqlite(copy,
                                       u"SELECT b.title, p.url FROM moz_bookmarks b JOIN moz_places p ON b.fk = p.id "
                                       "WHERE b.type = 1 AND p.url NOT LIKE 'place:%'"_s);
    for (const QStringList &row : rows)
        bookmarks.append({row[0], row[1], {}, {}});
    return bookmarks;
}

QString capitalized(const QString &text)
{
    return text.first(1).toUpper() + text.sliced(1);
}

class Bookmarks : public Provider
{
public:
    using Provider::Provider;

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        update();
        if (m_bookmarks.isEmpty())
            return {hint(u"No bookmarks found"_s, u"Check browser setting in Quick Launch config"_s)};
        QList<SearchResult> results;
        for (const Bookmark &bookmark : std::as_const(m_bookmarks)) {
            const bool found = std::ranges::any_of(
                std::array{bookmark.title, bookmark.url, bookmark.folder},
                [&](const QString &part) { return part.contains(text, Qt::CaseInsensitive); });
            if (!found)
                continue;
            QStringList parts{capitalized(bookmark.browser), bookmark.folder, bookmark.url};
            parts.removeAll(QString());
            SearchResult result = hint(bookmark.title.isEmpty() ? bookmark.url : bookmark.title,
                                       parts.join(u"  •  "_s));
            result.data[u"url"_s] = bookmark.url;
            results.append(result);
            if (results.size() == maxResults())
                break;
        }
        if (results.isEmpty())
            return {hint(u"No bookmarks matching "_s + text, u"Try a different search"_s)};
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        if (!result.data.contains(u"url"_s))
            return Stay;
        win::shellOpen(result.data[u"url"_s].toString());
        return Close;
    }

private:
    static SearchResult hint(const QString &title, const QString &description)
    {
        return {.title = title, .description = description, .icon = quickLaunchIcon(u"bookmark"_s)};
    }

    // The files of the enabled browsers with their modification times
    QList<std::tuple<Browser, QString, QDateTime>> sources() const
    {
        const QString wanted = option(u"browser"_s, u"all"_s), profile = option(u"profile"_s, u"Default"_s);
        QList<std::tuple<Browser, QString, QDateTime>> sources;
        const auto add = [&sources](const Browser &browser, const QString &file) {
            if (const QFileInfo info(file); info.isFile())
                sources.append(
                    {browser, file, std::max(info.lastModified(), QFileInfo(file + u"-wal"_s).lastModified())});
        };
        for (const Browser &browser : browsers()) {
            if (wanted != u"all" && wanted != browser.name)
                continue;
            if (!browser.isFirefox) {
                add(browser, u"%1/%2/Bookmarks"_s.arg(browser.path, profile));
                continue;
            }
            const QDir profiles(browser.path);
            for (const QString &name : profiles.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                add(browser, profiles.filePath(name + u"/places.sqlite"_s));
        }
        return sources;
    }

    void update()
    {
        QHash<QString, QDateTime> times;
        const auto all = sources();
        for (const auto &[browser, file, changed] : all)
            times.insert(file, changed);
        if (times == m_times)
            return;
        m_times = times;
        m_bookmarks.clear();
        for (const auto &[browser, file, changed] : all) {
            try {
                for (Bookmark &bookmark : browser.isFirefox ? readFirefox(file) : readChromium(file)) {
                    bookmark.browser = browser.name;
                    m_bookmarks.append(bookmark);
                }
            } catch (const std::exception &error) {
                qWarning().noquote() << "Could not read the bookmarks of" << browser.name << "-" << error.what();
            }
        }
    }

    QList<Bookmark> m_bookmarks;
    // The modification times of the loaded files
    QHash<QString, QDateTime> m_times;
};

} // namespace

Provider *makeBookmarks(const ProviderSettings &settings)
{
    return new Bookmarks(settings);
}
