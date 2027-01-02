#include "core/json_file.h"
#include "services/quick_launch/providers/providers.h"

namespace {

struct EmojiEntry
{
    QString emoji;
    QString name;
    QString group;
    // The name, aliases and tags in lowercase, separated by line breaks
    QString words;
};

const QList<EmojiEntry> &allEmoji()
{
    static const QList<EmojiEntry> all = [] {
        QList<EmojiEntry> entries;
        for (const QJsonValue &entry : readJsonArray(u":/quick_launch/emoji.json"_s)) {
            QStringList words{entry[u"name"].toString()};
            words << entry[u"aliases"].toVariant().toStringList() << entry[u"tags"].toVariant().toStringList();
            entries.append(
                {entry[u"emoji"].toString(), words.first(), entry[u"group"].toString(), words.join(u'\n').toLower()});
        }
        return entries;
    }();
    return all;
}

class Emoji : public Provider
{
public:
    using Provider::Provider;

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        QList<SearchResult> pinned, others;
        if (text.isEmpty()) {
            for (auto pin = m_pinned.begin(); pin != m_pinned.end(); ++pin)
                pinned.append(row({pin.key(), pin.value().toString(), {}, {}}, u"Pinned emoji"_s));
            std::ranges::sort(pinned, {}, &SearchResult::title);
            return pinned << SearchResult{.title = u"Emoji Search"_s,
                                          .description = u"Type a name to search emojis - e.g. smile, heart, fire"_s,
                                          .icon = quickLaunchIcon(u"emoji"_s)};
        }
        for (const EmojiEntry &entry : allEmoji()) {
            if (!entry.words.contains(text, Qt::CaseInsensitive))
                continue;
            if (m_pinned.contains(entry.emoji))
                pinned.append(row(entry, entry.group + u" - pinned"_s));
            else if (others.size() < maxResults())
                others.append(row(entry, entry.group));
        }
        return pinned + others;
    }

    Outcome open(const SearchResult &result) override
    {
        if (result.iconText.isEmpty())
            return Stay;
        copy(result.iconText);
        return Close;
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        if (action == u"copy") {
            copy(result.iconText);
            return Stay;
        }
        if (m_pinned.contains(result.iconText))
            m_pinned.remove(result.iconText);
        else
            m_pinned[result.iconText] = result.title;
        writeJson(FILE, m_pinned);
        return Refresh;
    }

private:
    SearchResult row(const EmojiEntry &entry, const QString &description) const
    {
        return {.title = entry.name,
                .description = description + u" - press Enter to copy"_s,
                .iconText = entry.emoji,
                .actions = {{u"copy"_s, u"Copy"_s},
                            {u"toggle_pin"_s, m_pinned.contains(entry.emoji) ? u"Unpin emoji"_s : u"Pin emoji"_s}}};
    }

    const QString FILE = paths::appData(u"services/quick_launch/emoji_pins.json"_s);
    // The key is the emoji and the value its name
    QJsonObject m_pinned = readJson(FILE);
};

} // namespace

Provider *makeEmoji(const ProviderSettings &settings)
{
    return new Emoji(settings);
}
