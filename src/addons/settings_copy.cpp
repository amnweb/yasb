#include "addons/settings_copy.h"

#include <QRegularExpression>

namespace {

// A line at the first level inside an object, together with the lines nested below it
using Statement = QStringList;

const QRegularExpression &property()
{
    static const QRegularExpression expression(uR"(^(?:readonly )?property \S+ (\w+)(?:: (.*))?$)"_s);
    return expression;
}

QStringList linesOf(const QString &text)
{
    QStringList lines = text.split(u'\n');
    for (QString &line : lines) {
        if (line.endsWith(u'\r'))
            line.chop(1);
    }
    return lines;
}

bool isBlank(const QString &line)
{
    return line.trimmed().isEmpty();
}

// The statements inside the object that starts at line start, including nested lines and closing brackets. Returns
// nothing if the object isn't closed.
std::optional<QList<Statement>> statementsIn(const QStringList &lines, qsizetype start)
{
    const QString &first = lines[start];
    const auto letter = std::ranges::find_if(first, [](QChar c) { return !c.isSpace(); });
    const QString outer = first.first(letter - first.begin()), indent = outer + u"    "_s;
    const qsizetype end = lines.indexOf(outer + u'}', start);
    if (end < 0)
        return std::nullopt;
    QList<Statement> statements;
    for (qsizetype index = start + 1; index < end; ++index) {
        const QString &line = lines[index];
        if (isBlank(line))
            continue;
        const bool inside = line.startsWith(indent);
        const QString text = inside ? line.sliced(indent.size()) : line;
        if (inside && !u" }])"_s.contains(text.front()))
            statements.append(Statement{text});
        else if (statements.isEmpty())
            statements.append(Statement{text});
        else
            statements.last().append(text);
    }
    return statements;
}

// The options declared in the Settings component of the widget
std::optional<QList<Statement>> optionsIn(const QString &text)
{
    const QStringList lines = linesOf(text);
    const auto start = std::ranges::find_if(
        lines, [](const QString &line) { return line.trimmed() == "component Settings: QtObject {"_L1; });
    return start == lines.end() ? std::nullopt : statementsIn(lines, start - lines.begin());
}

// Converts an option to a line for the user's settings block. Empty if the option has no value, because then it keeps
// its default.
Statement setting(const Statement &option, const QStringList &names)
{
    const QRegularExpressionMatch match = property().match(option.first());
    // A single property of a group, for example popupFont.pixelSize: 13
    if (!match.hasMatch())
        return option;
    if (!match.hasCaptured(2))
        return {};
    const QString name = match.captured(1), value = match.captured(2);
    Statement lines = option;
    // A group, for example popupIcons: PopupIcons {
    if (!value.isEmpty() && value.front().isUpper() && value.endsWith(u'{'))
        lines.first() = name + u" {"_s;
    else
        lines.first() = u"%1: %2%3"_s.arg(name, names.contains(value) ? u"settings."_s : QString(), value);
    return lines;
}

std::optional<QList<Statement>> copiedOptions(const QString &text)
{
    const auto options = optionsIn(text);
    if (!options)
        return std::nullopt;
    QStringList names;
    for (const Statement &option : *options) {
        if (const auto match = property().match(option.first()); match.hasMatch())
            names.append(match.captured(1));
    }
    QList<Statement> copied, comments;
    for (const Statement &option : *options) {
        const QString &first = option.first();
        if (first.startsWith("//"_L1)) {
            comments.append(Statement{first});
            continue;
        }
        const Statement copy = first.startsWith("required "_L1) ? Statement() : setting(option, names);
        if (!copy.isEmpty()) {
            copied += comments;
            copied.append(copy);
            comments.clear();
            continue;
        }
        // An option without a value keeps its comments, because its properties are set below it
        const auto match = property().match(first);
        const QString part = match.captured(1) + u'.';
        const bool hasParts = match.hasMatch() && std::ranges::any_of(*options, [&](const Statement &other) {
                                  return other.first().startsWith(part);
                              });
        if (!hasParts)
            comments.clear();
    }
    return copied;
}

QString copyText(const QString &widget, const QList<Statement> &settings, const QList<Statement> &others = {})
{
    const auto indented = [](const QList<Statement> &statements, const QString &indent) {
        QString text;
        for (const Statement &statement : statements) {
            for (const QString &line : statement)
                text += indent + line + u'\n';
        }
        return text;
    };
    return u"import Yasb.Widgets\n\n// YASB's "_s + widget + u" with its settings; change any value here\n"_s + widget
           + u" {\n    settings {\n"_s + indented(settings, u"        "_s) + u"    }\n"_s + indented(others, u"    "_s)
           + u"}\n"_s;
}

// The name of the option that a line sets, for example apps for "apps {". Empty for a comment.
QString settingName(const QString &line)
{
    static const QRegularExpression name(uR"(^([\w.]+)\s*[:{])"_s);
    return name.match(line).captured(1);
}

} // namespace

std::optional<QString> addons::settingsCopy(const QString &widget, const QString &text)
{
    const auto options = copiedOptions(text);
    return options ? std::optional(copyText(widget, *options)) : std::nullopt;
}

std::optional<addons::RefreshedCopy> addons::refreshCopy(const QString &widget, const QString &old, const QString &text)
{
    auto options = copiedOptions(text);
    const QStringList lines = linesOf(old);
    const QRegularExpression opening(uR"(^%1\s*\{$)"_s.arg(QRegularExpression::escape(widget)));
    const auto start = std::ranges::find_if(lines, [&](const QString &line) { return opening.match(line).hasMatch(); });
    if (!options || start == lines.end())
        return std::nullopt;
    const auto statements = statementsIn(lines, start - lines.begin());
    if (!statements)
        return std::nullopt;
    static const QRegularExpression settings(uR"(^settings\s*\{$)"_s);
    QList<std::pair<QString, Statement>> kept;
    QList<Statement> others;
    for (const Statement &statement : *statements) {
        if (!settings.match(statement.first()).hasMatch()) {
            others.append(statement);
            continue;
        }
        const auto inside = statementsIn(statement, 0);
        if (!inside)
            return std::nullopt;
        for (const Statement &option : *inside) {
            const QString name = settingName(option.first());
            if (name.isEmpty())
                continue;
            // If an option is set twice, the last one is used
            const auto same = std::ranges::find(kept, name, &std::pair<QString, Statement>::first);
            if (same == kept.end())
                kept.append({name, option});
            else
                same->second = option;
        }
    }
    for (Statement &option : *options) {
        const auto mine = std::ranges::find(kept, settingName(option.first()), &std::pair<QString, Statement>::first);
        if (mine == kept.end())
            continue;
        option = mine->second;
        kept.erase(mine);
    }
    RefreshedCopy copy{copyText(widget, *options, others), {}};
    for (const auto &[name, option] : kept)
        copy.dropped.append(name);
    return copy;
}
