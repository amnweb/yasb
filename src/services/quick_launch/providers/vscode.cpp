#include "core/json_file.h"
#include "services/quick_launch/file_icons.h"
#include "services/quick_launch/fuzzy.h"
#include "services/quick_launch/providers/providers.h"
#include "win/shell/shell.h"
#include "win/system/sqlite.h"

#include <QDir>

namespace {

struct Recent
{
    QString name;
    QString path;
    // The URI from VS Code, which can also point to another PC
    QString address;
    bool isFolder = false;
};

// Newer versions share this file with other editions of VS Code. The name of the folder is stored in the installed
// version.
QString stateFile()
{
    QDir versions(qEnvironmentVariable("LOCALAPPDATA") + u"/Programs/Microsoft VS Code"_s);
    for (const QFileInfo &version : versions.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time)) {
        const QString product = version.filePath() + u"/resources/app/product.json"_s;
        if (!QFileInfo::exists(product))
            continue;
        const QString folder = readJson(product)[u"sharedDataFolderName"].toString();
        const QString shared = u"%1/%2/sharedStorage/state.vscdb"_s.arg(QDir::homePath(), folder);
        if (!folder.isEmpty() && QFileInfo::exists(shared))
            return shared;
        break;
    }
    return qEnvironmentVariable("APPDATA") + u"/Code/User/globalStorage/state.vscdb"_s;
}

// Sorted from newest to oldest
QList<Recent> readRecents(const QString &file)
{
    QList<Recent> recents;
    if (!QFileInfo::exists(file))
        return recents;
    const auto rows = win::querySqlite(file,
                                       u"SELECT value FROM ItemTable WHERE key = 'history.recentlyOpenedPathsList'"_s);
    if (rows.isEmpty())
        return recents;
    const QJsonObject list = QJsonDocument::fromJson(rows[0].value(0).toUtf8()).object();
    for (const QJsonValue &entry : list[u"entries"].toArray()) {
        Recent recent{.address = entry[u"fileUri"].toString()};
        if (recent.address.isEmpty()) {
            recent.isFolder = true;
            recent.address = entry[u"folderUri"].toString(entry[u"workspace"][u"configPath"].toString());
        }
        if (recent.address.isEmpty())
            continue;
        const QUrl url(recent.address);
        // For example ssh-remote+server/var/www
        recent.path = url.isLocalFile() ? QDir::toNativeSeparators(url.toLocalFile())
                                        : QUrl::fromPercentEncoding(recent.address.toUtf8()).section(u"://"_s, 1);
        recent.name = entry[u"label"].toString(url.fileName(QUrl::FullyDecoded));
        // For example the root folder of a drive
        if (recent.name.isEmpty())
            recent.name = recent.path;
        recents.append(recent);
    }
    return recents;
}

// Rates how well the entry matches the text. 0 means no match.
double scoreOf(const QString &text, const Recent &recent)
{
    double score = 0;
    const QString words = QString(text).remove(u' ');
    for (const QString &part : {recent.name, recent.path}) {
        score = std::max(score, double(fuzzyScore(text, part).value_or(0)));
        score = std::max(score, double(fuzzyScore(words, part).value_or(0)) - 0.5);
    }
    if (score > 0)
        return score;
    const QString everything = recent.name + u'\n' + recent.path;
    if (everything.contains(text, Qt::CaseInsensitive))
        return 2.5;
    return std::ranges::all_of(text.split(u' ', Qt::SkipEmptyParts),
                               [&](const QString &word) { return everything.contains(word, Qt::CaseInsensitive); });
}

class Vscode : public Provider
{
public:
    using Provider::Provider;

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        const QString file = option(u"state_storage_path"_s, QString());
        const QList<Recent> recents = readRecents(file.isEmpty() ? stateFile() : win::expandEnvironment(file));
        if (text.isEmpty()) {
            const int half = maxResults() / 2;
            return group(u"Folders & Workspaces"_s, recents, true, half) + group(u"Files"_s, recents, false, half);
        }
        QList<std::pair<double, Recent>> found;
        for (const Recent &recent : recents) {
            if (const double score = scoreOf(text, recent); score > 0)
                found.append({score, recent});
        }
        std::ranges::stable_sort(found, std::greater(), &std::pair<double, Recent>::first);
        QList<SearchResult> results;
        for (const auto &[score, recent] : std::as_const(found))
            results.append(row(recent));
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        const QString kind = result.data[u"folder"_s].toBool() ? u"--folder-uri"_s : u"--file-uri"_s;
        // code is a script that would open a console window
        win::shellOpenHidden(u"code"_s, win::joinArguments({kind, result.data[u"address"_s].toString()}));
        return Close;
    }

private:
    static SearchResult row(const Recent &recent)
    {
        return {.title = recent.name,
                .description = recent.path,
                .icon = fileIcon(recent.name, recent.isFolder),
                .data = {{u"address"_s, recent.address}, {u"folder"_s, recent.isFolder}}};
    }

    static QList<SearchResult> group(const QString &title, const QList<Recent> &recents, bool folders, int most)
    {
        QList<SearchResult> rows;
        for (const Recent &recent : recents) {
            if (recent.isFolder == folders && rows.size() < most)
                rows.append(row(recent));
        }
        if (!rows.isEmpty())
            rows.prepend({.title = title, .isSeparator = true});
        return rows;
    }
};

} // namespace

Provider *makeVscode(const ProviderSettings &settings)
{
    return new Vscode(settings);
}
