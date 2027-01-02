#include "services/quick_launch/provider_list.h"

#include "core/background.h"
#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/search_thread.h"

#include <QThread>

namespace {

struct Kind
{
    // The name of the provider in the settings
    QString id;
    QString name;
    QString icon;
    QString placeholder;
    Provider *(*create)(const ProviderSettings &);
};

const QList<Kind> &kinds()
{
    static const QList<Kind> all{
        {u"apps"_s, u"Applications"_s, u"apps"_s, u"Search applications..."_s, makeApps},
        {u"bookmarks"_s, u"Browser Bookmarks"_s, u"bookmark"_s, u"Search bookmarks..."_s, makeBookmarks},
        {u"calculator"_s, u"Calculator"_s, u"calculator"_s, u"Type a math expression..."_s, makeCalculator},
        {u"clipboard_history"_s, u"Clipboard History"_s, u"clipboard"_s, u"Search clipboard history..."_s,
         makeClipboardHistory},
        {u"color"_s, u"Color"_s, u"color"_s, u"Enter a color value..."_s, makeColor},
        {u"binance"_s, u"Binance"_s, u"binance"_s, u"Search crypto prices..."_s, makeBinance},
        {u"currency"_s, u"Currency Converter"_s, u"currency"_s, u"Convert currency, e.g. 100 usd eur..."_s,
         makeCurrency},
        {u"dev_tools"_s, u"Developer Tools"_s, u"dev-tools"_s, u"Pick a tool or type a command..."_s, makeDevTools},
        {u"emoji"_s, u"Emoji Search"_s, u"emoji"_s, u"Search emojis..."_s, makeEmoji},
        {u"file_search"_s, u"File Search"_s, u"search"_s, u"Search files and folders..."_s, makeFileSearch},
        {u"hacker_news"_s, u"Hacker News"_s, u"hacker-news"_s, u"Search Hacker News..."_s, makeHackerNews},
        {u"ip_info"_s, u"IP / Network Info"_s, u"ip-info"_s, u"Pick a tool or type a command..."_s, makeIpInfo},
        {u"kill_process"_s, u"Process Killer"_s, u"kill-process"_s, u"Type a process name to kill..."_s,
         makeKillProcess},
        {u"port_viewer"_s, u"Port Viewer"_s, u"port"_s, u"Search open ports..."_s, makePortViewer},
        {u"settings"_s, u"Windows Settings"_s, u"settings"_s, u"Search Windows settings..."_s, makeSettings},
        {u"snippets"_s, u"Snippets"_s, u"snippet"_s, u"Search snippets..."_s, makeSnippets},
        {u"ssh"_s, u"SSH"_s, u"ssh"_s, u"Search SSH hosts..."_s, makeSsh},
        {u"system_commands"_s, u"System Commands"_s, u"system"_s, u"Search system commands..."_s, makeSystemCommands},
        {u"unit_converter"_s, u"Unit Converter"_s, u"unit"_s, u"Convert units, e.g. 10 kg to lb..."_s,
         makeUnitConverter},
        {u"web_search"_s, u"Web Search"_s, u"web-search"_s, u"Search the web..."_s, makeWebSearch},
        {u"window_switcher"_s, u"Window Switcher"_s, u"windows-switcher"_s, u"Switch to window..."_s,
         makeWindowSwitcher},
        {u"windows_terminal"_s, u"Terminal"_s, u"windows-terminal"_s, u"Search terminal profiles..."_s,
         makeWindowsTerminal},
        {u"world_clock"_s, u"World Clock"_s, u"clock"_s, u"Search cities or timezones..."_s, makeWorldClock},
        {u"vscode"_s, u"VSCode"_s, u"vscode"_s, u"Search VSCode recents..."_s, makeVscode},
        {u"github_notifications"_s, u"GitHub"_s, u"github"_s, u"GitHub Notifications"_s, makeGithubNotifications},
        {u"wsl"_s, u"WSL"_s, u"wsl"_s, u"Search WSL distributions..."_s, makeWsl},
    };
    return all;
}

} // namespace

// Creates and runs the providers on the search thread
class ProviderRunner : public QObject
{
public:
    struct Item
    {
        QString id;
        QString prefix;
        std::unique_ptr<Provider> provider;
    };

    QList<SearchResult> search(QString text, const Cancelled &cancelled, int maxResults) const
    {
        while (text.startsWith(u' '))
            text.removeFirst();
        // If the text starts with the prefix of a provider, only search with this one
        for (const Item &item : items) {
            if (!item.prefix.isEmpty() && text.startsWith(item.prefix + u' '))
                return resultsOf(item, text.sliced(item.prefix.size()).trimmed(), cancelled).mid(0, maxResults);
        }
        QList<SearchResult> results;
        text = text.trimmed();
        for (const Item &item : items) {
            if (cancelled || results.size() >= maxResults)
                break;
            if (item.prefix.isEmpty() && item.provider->accepts(text))
                results.append(resultsOf(item, text, cancelled));
        }
        return results.mid(0, maxResults);
    }

    std::vector<Item> items;

private:
    static QList<SearchResult> resultsOf(const Item &item, const QString &text, const Cancelled &cancelled)
    {
        QList<SearchResult> results;
        try {
            results = item.provider->search(text, cancelled);
        } catch (...) {
            // Show the error as a result, so that the results of other providers are still visible
            const QString error = background::caught(u"Quick Launch could not search in %1"_s.arg(item.id));
            results = {
                {.title = u"Something went wrong"_s, .description = error, .icon = quickLaunchIcon(u"warning"_s)}};
        }
        for (SearchResult &result : results)
            result.provider = item.id;
        return results;
    }
};

std::shared_ptr<ProviderList> ProviderList::with(const Settings &settings, int maxResults)
{
    static QList<std::weak_ptr<ProviderList>> all;
    all.removeIf([](const std::weak_ptr<ProviderList> &list) { return list.expired(); });
    for (const auto &known : std::as_const(all)) {
        const std::shared_ptr<ProviderList> list = known.lock();
        if (list->m_settings == settings && list->m_maxResults == maxResults)
            return list;
    }
    // Use deleteLater, because the last user can release it while changed() is being emitted
    std::shared_ptr<ProviderList> made(new ProviderList(settings, maxResults),
                                       [](ProviderList *list) { list->deleteLater(); });
    all.append(made);
    return made;
}

ProviderList::ProviderList(const Settings &settings, int maxResults)
    : m_settings(settings)
    , m_maxResults(maxResults)
    , m_runner(new ProviderRunner)
{
    struct Chosen
    {
        const Kind *kind;
        QVariantMap options;
        QString prefix;
        int priority;
    };
    QList<Chosen> chosen;
    for (const Kind &kind : kinds()) {
        const QVariantMap options = settings.value(kind.id).toMap();
        if (!options.value(u"enabled"_s, false).toBool())
            continue;
        const QString prefix = options.value(u"prefix"_s).toString();
        chosen.append({&kind, options, prefix == u"*" ? QString() : prefix, options.value(u"priority"_s).toInt()});
    }
    std::ranges::stable_sort(chosen, {}, &Chosen::priority);
    for (const Chosen &each : std::as_const(chosen)) {
        m_entries.append({each.kind->id, each.kind->name, each.kind->placeholder, quickLaunchIcon(each.kind->icon),
                          each.prefix, each.options.value(u"show_preview"_s, true).toBool()});
    }
    m_runner->moveToThread(searchThread());
    // Create the providers on the search thread, because their constructors can read files
    onSearchThread([this, owner = QPointer<QObject>(this), runner = m_runner, chosen, maxResults] {
        for (const Chosen &each : chosen) {
            std::unique_ptr<Provider> provider(each.kind->create({each.options, maxResults, owner}));
            connect(provider.get(), &Provider::changed, runner, [this, owner] {
                background::post([this, owner] {
                    if (owner)
                        emit changed();
                });
            });
            runner->items.push_back({each.kind->id, each.prefix, std::move(provider)});
        }
    });
}

ProviderList::~ProviderList()
{
    // Deleted on the search thread after all queued work has finished
    m_runner->deleteLater();
}

const ProviderList::Entry *ProviderList::find(const QString &id) const
{
    const auto entry = std::ranges::find(m_entries, id, &Entry::id);
    return entry != m_entries.end() ? &*entry : nullptr;
}

void ProviderList::search(const QString &text, const Cancelled &cancelled,
                          std::function<void(const QList<SearchResult> &)> done)
{
    onSearchThread([runner = m_runner, text, cancelled, maxResults = m_maxResults, done = std::move(done)] {
        if (cancelled)
            return;
        const QList<SearchResult> results = runner->search(text, cancelled, maxResults);
        background::post([cancelled, results, done] {
            if (!cancelled)
                done(results);
        });
    });
}

void ProviderList::run(const SearchResult &result, std::function<Provider::Outcome(Provider &)> work,
                       std::function<void(Provider::Outcome)> done)
{
    onSearchThread([runner = m_runner, title = result.title, id = result.provider, work = std::move(work),
                    done = std::move(done)] {
        const auto item = std::ranges::find(runner->items, id, &ProviderRunner::Item::id);
        if (item == runner->items.end())
            return;
        Provider::Outcome outcome = Provider::Stay;
        try {
            outcome = work(*item->provider);
        } catch (...) {
            const QString failure = u"Quick Launch could not run '%1' of %2"_s.arg(title, id);
            if (const QString error = background::caught(failure); error != failure)
                qWarning().noquote() << failure << "-" << error;
        }
        background::post([done, outcome] { done(outcome); });
    });
}

void ProviderList::forEach(std::function<void(Provider &)> work)
{
    onSearchThread([runner = m_runner, work = std::move(work)] {
        for (const ProviderRunner::Item &item : runner->items)
            work(*item.provider);
    });
}
