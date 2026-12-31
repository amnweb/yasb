#include "core/json_file.h"
#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"
#include "win/shell/shell.h"

#include <QRegularExpression>
#include <QTimer>
#include <QUrlQuery>
#include <QXmlStreamReader>

namespace {

// Delay before sending a request while the user is typing, in milliseconds
constexpr int TYPING = 400;

// id is the name of the topic on hnrss.org
const QList<Tool> &topics()
{
    static const QList<Tool> all{
        {u"frontpage"_s, u"Front Page"_s, u"Top stories on Hacker News right now"_s},
        {u"newest"_s, u"Newest"_s, u"Most recently submitted stories"_s},
        {u"best"_s, u"Best"_s, u"Highest-voted stories overall"_s},
        {u"ask"_s, u"Ask HN"_s, u"Questions and discussions from the community"_s},
        {u"show"_s, u"Show HN"_s, u"Community projects and launches"_s},
        {u"jobs"_s, u"Jobs"_s, u"Job postings from YC companies"_s},
        {u"bestcomments"_s, u"Best Comments"_s, u"Highly voted comments from across Hacker News"_s},
        {u"active"_s, u"Active"_s, u"Posts with the most active ongoing discussions"_s},
    };
    return all;
}

QJsonArray readFeed(const QByteArray &feed)
{
    QJsonArray stories;
    QJsonObject story;
    QXmlStreamReader xml(feed);
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == "item"_L1) {
            story = {};
        } else if (xml.isEndElement() && xml.name() == "item"_L1) {
            stories.append(story);
        } else if (xml.isStartElement() && xml.name() != "rss"_L1 && xml.name() != "channel"_L1) {
            static const QHash<QString, QString> names{{u"title"_s, u"title"_s},
                                                       {u"link"_s, u"link"_s},
                                                       {u"pubDate"_s, u"date"_s},
                                                       {u"creator"_s, u"creator"_s},
                                                       {u"comments"_s, u"comments_url"_s}};
            const QString name = xml.name().toString();
            const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            if (names.contains(name)) {
                story[names[name]] = text;
            } else if (name == u"description") {
                static const QRegularExpression counts(u"(Points|Comments):\\s*(\\d+)"_s);
                for (const auto &match : counts.globalMatch(text))
                    story[match.captured(1).toLower()] = match.captured(2).toInt();
            }
        }
    }
    return stories;
}

class HackerNews : public Provider
{
public:
    explicit HackerNews(const ProviderSettings &settings)
        : Provider(settings)
        , m_saved(readJson(FILE))
    {
        m_typing.setSingleShot(true);
        connect(&m_typing, &QTimer::timeout, this, &HackerNews::load);
    }

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        const auto [topic, words] = splitCommand(text);
        if (std::ranges::find(topics(), topic, &Tool::id) != topics().end())
            return stories(topic, words);
        if (const auto rows = toolRows(topics(), quickLaunchIcon(ICON), text); !rows.isEmpty())
            return rows;
        return stories(u"newest"_s, text);
    }

    Outcome open(const SearchResult &result) override
    {
        const QString link = result.data[u"link"_s].toString();
        if (link.isEmpty())
            return Stay;
        win::shellOpen(link);
        return Close;
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        if (action == u"copy_url") {
            copy(result.data[u"link"_s].toString());
            return Stay;
        }
        win::shellOpen(result.data[u"comments"_s].toString());
        return Close;
    }

private:
    QList<SearchResult> stories(const QString &topic, const QString &words)
    {
        const QString key = topic + u':' + words;
        const QJsonValue saved = m_saved[key];
        const double age = double(QDateTime::currentSecsSinceEpoch()) - saved[u"ts"].toDouble();
        const bool failed = m_failed == key;
        m_failed.clear();
        if (saved.isObject() && (age < freshness() || failed))
            return rowsOf(saved[u"items"].toArray());
        if (failed) {
            return {{.title = u"Failed to load stories"_s,
                     .description = u"Check your internet connection and try again"_s,
                     .icon = quickLaunchIcon(ICON)}};
        }
        // Wait until the user has stopped typing, otherwise every letter would send a request
        m_topic = topic;
        m_words = words;
        m_typing.start(words.isEmpty() ? 0 : TYPING);
        return {{.title = u"Loading stories..."_s,
                 .description = u"From Hacker News"_s,
                 .icon = quickLaunchIcon(ICON),
                 .isLoading = true}};
    }

    QList<SearchResult> rowsOf(const QJsonArray &stories) const
    {
        if (stories.isEmpty())
            return {
                {.title = u"No stories found"_s, .description = u"Try other words"_s, .icon = quickLaunchIcon(ICON)}};
        QList<SearchResult> rows;
        for (const QJsonValue &story : stories) {
            QStringList parts;
            if (story[u"points"].isDouble())
                parts.append(u"%1 points"_s.arg(story[u"points"].toInt()));
            if (story[u"comments"].isDouble())
                parts.append(u"%1 comments"_s.arg(story[u"comments"].toInt()));
            if (const QString creator = story[u"creator"].toString(); !creator.isEmpty())
                parts.append(u"by "_s + creator);
            const QString date = story[u"date"].toString();
            const QDateTime time = QDateTime::fromString(date, Qt::RFC2822Date);
            if (!date.isEmpty())
                parts.append(time.isValid() ? timeAgo(time) : date);
            SearchResult row{
                .title = story[u"title"].toString(u"Untitled"_s),
                .description = parts.join(u" │ "_s),
                .icon = quickLaunchIcon(ICON),
                .data = {{u"link"_s, story[u"link"].toString()}, {u"comments"_s, story[u"comments_url"].toString()}}};
            if (!row.data[u"comments"_s].toString().isEmpty())
                row.actions.append({u"open_comments"_s, u"Open HN comments"_s});
            if (!row.data[u"link"_s].toString().isEmpty())
                row.actions.append({u"copy_url"_s, u"Copy URL"_s});
            rows.append(row);
        }
        return rows;
    }

    void load()
    {
        const QString key = m_topic + u':' + m_words;
        if (m_loading.contains(key))
            return;
        m_loading.insert(key);
        QUrl url(option(u"server"_s, u"https://hnrss.org"_s) + u'/' + m_topic);
        QUrlQuery query{{u"count"_s, QString::number(option(u"max_items"_s, 30))}};
        if (!m_words.isEmpty())
            query.addQueryItem(u"q"_s, QString::fromLatin1(QUrl::toPercentEncoding(m_words)));
        url.setQuery(query);
        QNetworkRequest request(url);
        request.setTransferTimeout(10'000);
        fetch(request, [this, key](const http::Reply &reply) {
            m_loading.remove(key);
            if (reply.error.isEmpty()) {
                const double now = double(QDateTime::currentSecsSinceEpoch());
                m_saved[key] = QJsonObject{{u"ts"_s, now}, {u"items"_s, readFeed(reply.body)}};
                // Don't show outdated results unless there is no connection
                for (const QString &known : m_saved.keys()) {
                    if (now - m_saved[known][u"ts"].toDouble() > freshness() * 6)
                        m_saved.remove(known);
                }
                writeJson(FILE, m_saved);
            } else {
                qWarning().noquote() << "Could not load the stories of Hacker News -" << reply.error;
                m_failed = key;
            }
            emit changed();
        });
    }

    // In seconds
    int freshness() const { return option(u"cache_ttl"_s, 300); }

    const QString ICON = u"hacker-news"_s;
    const QString FILE = paths::appData(u"services/quick_launch/hacker_news.json"_s);
    // Contains {ts, items} for each topic:words
    QJsonObject m_saved;
    QSet<QString> m_loading;
    // The key that could not be loaded. It is cleared after the error was shown.
    QString m_failed;
    // The topic and words to load after the user has stopped typing
    QString m_topic;
    QString m_words;
    QTimer m_typing;
};

} // namespace

Provider *makeHackerNews(const ProviderSettings &settings)
{
    return new HackerNews(settings);
}
