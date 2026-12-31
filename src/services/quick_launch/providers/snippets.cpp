#include "core/background.h"
#include "core/json_file.h"
#include "services/quick_launch/providers/providers.h"
#include "win/system/type_text.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QTimer>
#include <QUuid>

#include <ctime>

namespace {

// Formats the current time with the placeholders of strftime. Returns nothing if one of them isn't supported by
// Windows.
std::optional<QString> formatNow(const QString &format)
{
    static const QRegularExpression known(u"^([^%]|%[aAbBcCdDeFgGhHIjmMnprRStTuUVwWxXyYzZ%])+$"_s,
                                          QRegularExpression::DotMatchesEverythingOption);
    if (!known.match(format).hasMatch())
        return std::nullopt;
    const std::time_t now = std::time(nullptr);
    std::tm parts{};
    localtime_s(&parts, &now);
    wchar_t text[512];
    const size_t size = std::wcsftime(text, std::size(text), reinterpret_cast<const wchar_t *>(format.utf16()), &parts);
    return QString::fromWCharArray(text, qsizetype(size));
}

// Replaces {{date}}, {{time}} and {{datetime}}, which can have a format such as {{date:%d.%m.%Y}}, {{clipboard}} and
// {{username}}
QString fillIn(const QString &text)
{
    static const QRegularExpression variable(u"\\{\\{(\\w+)(?::([^}]+))?\\}\\}"_s);
    static const QHash<QString, QString> formats{
        {u"date"_s, u"%Y-%m-%d"_s}, {u"time"_s, u"%H:%M:%S"_s}, {u"datetime"_s, u"%Y-%m-%d %H:%M:%S"_s}};
    QString result;
    qsizetype end = 0;
    for (const auto &match : variable.globalMatch(text)) {
        const QString name = match.captured(1).toLower();
        QString value = match.captured();
        if (formats.contains(name))
            value = formatNow(match.hasCaptured(2) ? match.captured(2) : formats[name]).value_or(value);
        else if (name == u"clipboard")
            value = background::ask([] { return QGuiApplication::clipboard()->text(); });
        else if (name == u"username")
            value = qEnvironmentVariable("USERNAME");
        result += QStringView(text).sliced(end, match.capturedStart() - end) + value;
        end = match.capturedEnd();
    }
    return result + QStringView(text).sliced(end);
}

double now()
{
    return double(QDateTime::currentMSecsSinceEpoch()) / 1000;
}

class Snippets : public Provider
{
public:
    explicit Snippets(const ProviderSettings &settings)
        : Provider(settings)
    {
        for (const QJsonValue &snippet : readJsonArray(FILE)) {
            if (!snippet[u"content"].toString().isEmpty())
                m_snippets.append(snippet.toObject());
        }
    }

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        std::ranges::stable_sort(m_snippets, std::greater(),
                                 [](const QJsonObject &snippet) { return snippet[u"last_used"].toDouble(); });
        QList<SearchResult> results;
        for (const QJsonObject &snippet : std::as_const(m_snippets)) {
            if (snippet[u"title"].toString().contains(text, Qt::CaseInsensitive)
                || snippet[u"content"].toString().contains(text, Qt::CaseInsensitive))
                results.append(row(snippet));
        }
        if (text.isEmpty()) {
            results = results.mid(0, maxResults() - 1);
            results.append({.title = u"Create new snippet"_s,
                            .description = u"Add a new text snippet"_s,
                            .icon = quickLaunchIcon(ICON),
                            .preview = form({}, {})});
        }
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        QJsonObject *snippet = find(result);
        // If the snippet is new or being edited, its form is open
        if (snippet == nullptr || result.preview.kind == Preview::Edit)
            return Stay;
        const QString text = fillIn((*snippet)[u"content"].toString());
        (*snippet)[u"last_used"_s] = now();
        (*snippet)[u"use_count"_s] = (*snippet)[u"use_count"].toInt() + 1;
        save();
        // Wait until the popup has closed and the previous window has the focus again
        QTimer::singleShot(option(u"type_delay"_s, 200), this, [text] { win::typeText(text); });
        return Close;
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        const QJsonObject *snippet = find(result);
        if (snippet == nullptr)
            return Stay;
        if (action == u"copy") {
            copy(fillIn((*snippet)[u"content"].toString()));
            return Stay;
        }
        if (action == u"edit") {
            m_edited = idOf(*snippet);
        } else if (action == u"delete") {
            const QString id = idOf(*snippet);
            m_snippets.removeIf([&](const QJsonObject &known) { return idOf(known) == id; });
            save();
        }
        return Refresh;
    }

    Outcome submit(const QString &action, const SearchResult &result, const QVariantMap &values) override
    {
        const QString content = values[u"content"_s].toString(), title = values[u"title"_s].toString().trimmed();
        if (action == u"save_snippet") {
            if (content.isEmpty())
                return Stay;
            QJsonObject *snippet = find(result);
            if (snippet == nullptr) {
                m_snippets.append(QJsonObject{{u"id"_s, QUuid::createUuid().toString(QUuid::WithoutBraces)},
                                              {u"created"_s, now()},
                                              {u"last_used"_s, now()},
                                              {u"use_count"_s, 0}});
                snippet = &m_snippets.last();
            }
            (*snippet)[u"title"_s] = title.isEmpty() ? u"Untitled"_s : title;
            (*snippet)[u"content"_s] = content;
            save();
        }
        m_edited.clear();
        return Refresh;
    }

    void cancelEdit() override { m_edited.clear(); }
    void popupClosed() override { m_edited.clear(); }

private:
    static QString idOf(const QJsonObject &snippet) { return snippet[u"id"].toString(); }

    QJsonObject *find(const SearchResult &result)
    {
        const auto snippet = std::ranges::find(m_snippets, result.data.value(u"id"_s).toString(), idOf);
        return snippet != m_snippets.end() ? &*snippet : nullptr;
    }

    static Preview form(const QString &title, const QString &content)
    {
        return {
            .kind = Preview::Edit,
            .fields = {{u"title"_s, u"text"_s, u"Title"_s, u"Snippet name"_s, title},
                       {u"content"_s, u"multiline"_s, u"Content"_s, u"Snippet text that will be typed..."_s, content}},
            .action = u"save_snippet"_s};
    }

    SearchResult row(const QJsonObject &snippet) const
    {
        const QString title = snippet[u"title"].toString(u"Untitled"_s), content = snippet[u"content"].toString();
        SearchResult result{.title = title, .icon = quickLaunchIcon(ICON), .data = {{u"id"_s, idOf(snippet)}}};
        if (idOf(snippet) == m_edited) {
            result.description = u"Editing..."_s;
            result.preview = form(title, content);
            return result;
        }
        const QString firstLine = content.section(u'\n', 0, 0);
        result.description = firstLine.size() > 80 ? firstLine.first(80) + u"..."_s : firstLine;
        result.preview = {.kind = Preview::Text, .text = content, .title = title};
        result.actions = {{u"copy"_s, u"Copy to clipboard"_s},
                          {u"edit"_s, u"Edit snippet"_s},
                          {.id = u"delete"_s, .label = u"Delete snippet"_s, .separatorBefore = true}};
        return result;
    }

    void save()
    {
        QJsonArray all;
        for (const QJsonObject &snippet : std::as_const(m_snippets))
            all.append(snippet);
        writeJson(FILE, QJsonDocument(all));
    }

    const QString ICON = u"snippet"_s;
    const QString FILE = paths::appData(u"services/quick_launch/snippets.json"_s);
    // {id, title, content, created, last_used, use_count}
    QList<QJsonObject> m_snippets;
    // The ID of the snippet that is being edited
    QString m_edited;
};

} // namespace

Provider *makeSnippets(const ProviderSettings &settings)
{
    return new Snippets(settings);
}
