#include "services/quick_launch/providers/providers.h"
#include "win/shell/shell.h"

namespace {

struct Engine
{
    QString id;
    QString name;
    // {} is replaced by the search text
    QString url;
    QString icon;
    QString description;
};

QList<Engine> knownEngines()
{
    const auto engine = [](const QString &id, const QString &name, const QString &url, const QString &description) {
        return Engine{id, name, url, quickLaunchIcon(u"web-"_s + (id == u"x" ? u"x-twitter"_s : id)), description};
    };
    return {
        engine(u"google"_s, u"Google"_s, u"https://www.google.com/search?q={}"_s, u"Search the web with Google"_s),
        engine(u"bing"_s, u"Bing"_s, u"https://www.bing.com/search?q={}"_s, u"Search the web with Bing"_s),
        engine(u"brave"_s, u"Brave"_s, u"https://search.brave.com/search?q={}"_s, u"Private web search with Brave"_s),
        engine(u"duckduckgo"_s, u"DuckDuckGo"_s, u"https://duckduckgo.com/?q={}"_s, u"Private web search"_s),
        engine(u"wikipedia"_s, u"Wikipedia"_s, u"https://en.wikipedia.org/w/index.php?search={}"_s,
               u"Search Wikipedia articles"_s),
        engine(u"github"_s, u"GitHub"_s, u"https://github.com/search?q={}"_s, u"Search GitHub repositories and code"_s),
        engine(u"youtube"_s, u"YouTube"_s, u"https://www.youtube.com/results?search_query={}"_s,
               u"Search YouTube videos"_s),
        engine(u"reddit"_s, u"Reddit"_s, u"https://www.reddit.com/search/?q={}"_s,
               u"Search Reddit posts and communities"_s),
        engine(u"x"_s, u"X (Twitter)"_s, u"https://twitter.com/search?q={}"_s, u"Search X (formerly Twitter) posts"_s),
        engine(u"stackoverflow"_s, u"Stack Overflow"_s, u"https://stackoverflow.com/search?q={}"_s,
               u"Search programming Q&A"_s),
    };
}

class WebSearch : public Provider
{
public:
    explicit WebSearch(const ProviderSettings &settings)
        : Provider(settings)
        , m_engines(knownEngines())
    {
        for (const QVariant &custom : option(u"custom_engines"_s, QVariantList())) {
            const QVariantMap map = custom.toMap();
            const Engine engine{map[u"engine"_s].toString(), map[u"name"_s].toString(), map[u"url"_s].toString(),
                                imageUrl(map[u"icon"_s].toString()), map[u"description"_s].toString()};
            const auto known = std::ranges::find(m_engines, engine.id, &Engine::id);
            if (known != m_engines.end())
                *known = engine;
            else
                m_engines.append(engine);
        }
        const QStringList removed = option(u"remove_engines"_s, QStringList());
        m_engines.removeIf([&](const Engine &engine) { return removed.contains(engine.id); });
        // The default search engine comes first, followed by all others
        const QString first = option(u"engine"_s, u"google"_s);
        std::ranges::stable_partition(m_engines, [&](const Engine &engine) { return engine.id == first; });
    }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        const QString icon = quickLaunchIcon(u"web-search"_s);
        if (text.isEmpty()) {
            return {{.title = u"Search %1..."_s.arg(m_engines.isEmpty() ? u"the web"_s : m_engines.first().name),
                     .description = u"Type your search query"_s,
                     .icon = icon}};
        }
        QList<SearchResult> results;
        for (const Engine &engine : std::as_const(m_engines)) {
            const QString words = QString::fromLatin1(QUrl::toPercentEncoding(text, " ")).replace(u' ', u'+');
            results.append({.title = u"Search %1 for \"%2\""_s.arg(engine.name, text),
                            .description = engine.description,
                            .icon = engine.icon.isEmpty() ? icon : engine.icon,
                            .data = {{u"url"_s, QString(engine.url).replace(u"{}"_s, words)}}});
        }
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
    QList<Engine> m_engines;
};

} // namespace

Provider *makeWebSearch(const ProviderSettings &settings)
{
    return new WebSearch(settings);
}
