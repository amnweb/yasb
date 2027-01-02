#include "services/quick_launch/file_icons.h"
#include "services/quick_launch/files/disk_search.h"
#include "services/quick_launch/files/everything.h"
#include "services/quick_launch/files/index_search.h"
#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"
#include "win/shell/shell.h"

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QMimeData>
#include <QTimer>

namespace {

// After Everything was started: the time between two checks in milliseconds, and the number of checks
constexpr int CHECK_INTERVAL = 500;
constexpr int MOST_CHECKS = 20;

SearchResult hint(const QString &title, const QString &description, const QString &icon = u"search"_s)
{
    return {.title = title, .description = description, .icon = quickLaunchIcon(icon)};
}

QString shortened(const QString &folder)
{
    const QString home = QDir::toNativeSeparators(QDir::homePath());
    const bool isInHome = folder.compare(home, Qt::CaseInsensitive) == 0
                          || folder.startsWith(home + u'\\', Qt::CaseInsensitive);
    return isInHome ? u'~' + folder.sliced(home.size()) : folder;
}

class FileSearch : public Provider
{
public:
    explicit FileSearch(const ProviderSettings &settings)
        : Provider(settings)
        , m_wanted(option(u"backend"_s, u"auto"_s))
    {
        m_startCheck.setInterval(CHECK_INTERVAL);
        connect(&m_startCheck, &QTimer::timeout, this, [this] {
            const bool isRunning = everything::isRunning();
            if (!isRunning && ++m_checks < MOST_CHECKS)
                return;
            m_startCheck.stop();
            if (!isRunning)
                qWarning() << "Everything didn't start";
            emit changed();
        });
    }

    QList<SearchResult> search(const QString &text, const Cancelled &cancelled) override
    {
        const Backend backend = chooseBackend();
        if (backend == Everything && m_wanted == u"everything" && !everything::isRunning())
            return {startRow()};
        if (backend == None)
            return {hint(u"No search backend available"_s, u"Install Everything or enable Windows Search indexer"_s)};
        if (text.isEmpty()) {
            static const QHash<Backend, QString> names{
                {Everything, u"Everything"_s}, {Index, u"Windows Search"_s}, {Disk, u"Disk Search"_s}};
            return {hint(u"Search files and folders"_s, u"Backend: "_s + names[backend])};
        }
        QList<FoundFile> found;
        if (backend == Everything)
            found = everything::search(text, maxResults());
        else if (backend == Index)
            found = searchIndex(text, maxResults());
        else
            found = searchDisk(text, maxResults(), cancelled);
        QList<SearchResult> results;
        for (const FoundFile &file : std::as_const(found)) {
            if (cancelled)
                return {};
            results.append(row(file));
        }
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        const QString action = result.data[u"action"_s].toString();
        if (action == u"start") {
            win::shellOpenHidden(everything::program(), u"-startup"_s);
            m_checks = 0;
            m_startCheck.start();
            return Refresh;
        }
        if (action == u"install") {
            win::shellOpen(u"https://www.voidtools.com/"_s);
            return Close;
        }
        if (result.path.isEmpty() || !fileTimes(result.path))
            return Stay;
        win::shellOpen(result.path);
        return Close;
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        if (!fileTimes(result.path))
            return Stay;
        if (action == u"reveal_in_explorer") {
            win::showInExplorer(result.path);
            return Close;
        }
        if (action == u"copy_path") {
            copy(result.path);
        } else {
            background::post([path = result.path] {
                auto *data = new QMimeData;
                data->setUrls({QUrl::fromLocalFile(path)});
                QGuiApplication::clipboard()->setMimeData(data);
            });
        }
        return Stay;
    }

private:
    enum Backend { None, Everything, Index, Disk };

    Backend chooseBackend()
    {
        if (m_wanted == u"everything" || (m_wanted == u"auto" && everything::isRunning()))
            return Everything;
        if (m_wanted == u"disk")
            return Disk;
        if (!m_hasIndex)
            m_hasIndex = hasFileIndex();
        if (*m_hasIndex)
            return Index;
        return m_wanted == u"index" ? None : Disk;
    }

    SearchResult startRow() const
    {
        if (m_startCheck.isActive()) {
            SearchResult result = hint(u"Starting Everything..."_s, u"Please wait"_s);
            result.isLoading = true;
            return result;
        }
        const bool isInstalled = !everything::program().isEmpty();
        SearchResult result = isInstalled
                                  ? hint(u"Everything is not running"_s, u"Click to launch Everything"_s, u"warning"_s)
                                  : hint(u"Everything is not installed"_s, u"Click to download from voidtools.com"_s,
                                         u"warning"_s);
        result.data[u"action"_s] = isInstalled ? u"start"_s : u"install"_s;
        return result;
    }

    SearchResult row(const FoundFile &file) const
    {
        const QString name = file.path.section(u'\\', -1), folder = file.path.chopped(name.size() + 1);
        const QString size = file.isFolder ? QString() : sizeText(file.size);
        SearchResult result{.title = name, .icon = fileIcon(name, file.isFolder), .path = file.path};
        if (option(u"show_path"_s, true))
            result.description = (file.size > 0 && !file.isFolder ? size + u" - "_s : QString()) + shortened(folder);
        result.preview = {.kind = Preview::Text, .icon = result.icon, .title = name, .subtitle = file.path};
        if (!file.isFolder)
            result.preview.metadata.append({u"File Size"_s, size});
        if (const auto times = fileTimes(file.path)) {
            const QString format = u"yyyy-MM-dd HH:mm"_s;
            result.preview.metadata.append({u"Created"_s, times->created.toString(format)});
            result.preview.metadata.append({u"Last Modified"_s, times->modified.toString(format)});
        }
        result.actions = {{u"reveal_in_explorer"_s, u"Reveal in Explorer"_s}, {u"copy_path"_s, u"Copy path"_s}};
        if (!file.isFolder)
            result.actions.append({u"copy_file"_s, u"Copy file"_s});
        return result;
    }

    // auto, everything, index or disk
    const QString m_wanted;
    std::optional<bool> m_hasIndex;
    QTimer m_startCheck;
    int m_checks = 0;
};

} // namespace

Provider *makeFileSearch(const ProviderSettings &settings)
{
    return new FileSearch(settings);
}
