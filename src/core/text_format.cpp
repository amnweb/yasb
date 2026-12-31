#include "core/text_format.h"

#include <QDebug>
#include <QRegularExpression>
#include <QSet>

namespace {

// Looks up the value of a field, for example win[process][name]
std::optional<QVariant> look(const QString &field, const QVariantMap &values)
{
    static const QRegularExpression whole(uR"(^(\w+)((?:\[[^\[\]]+\])*)$)"_s), key(uR"(\[([^\[\]]+)\])"_s);
    const QRegularExpressionMatch match = whole.match(field);
    if (!match.hasMatch() || !values.contains(match.captured(1)))
        return std::nullopt;
    QVariant value = values[match.captured(1)];
    for (const QRegularExpressionMatch &part : key.globalMatch(match.captured(2))) {
        const QVariantMap map = value.toMap();
        if (!map.contains(part.captured(1)))
            return std::nullopt;
        value = map[part.captured(1)];
    }
    return value;
}

// Formats a value with a format such as >20 or .10
std::optional<QString> shown(const QVariant &value, const QString &format)
{
    const bool number = value.typeId() != QMetaType::QString && value.canConvert<qlonglong>();
    if (format.isEmpty())
        return value.toString();
    static const QRegularExpression pattern(uR"(^(?:(.)?([<>^]))?(0)?(\d+)?(?:\.(\d+))?([sdxX])?$)"_s);
    const QRegularExpressionMatch match = pattern.match(format);
    const QString type = match.captured(6);
    if (!match.hasMatch() || (number ? type == u"s"_s || match.hasCaptured(5) : !type.isEmpty() && type != u"s"_s))
        return std::nullopt;
    QString text = value.toString();
    if (type.compare(u"x"_s, Qt::CaseInsensitive) == 0)
        text = QString::number(value.toLongLong(), 16);
    if (type == u"X"_s)
        text = text.toUpper();
    if (match.hasCaptured(5))
        text.truncate(match.captured(5).toInt());
    const bool zeros = match.hasCaptured(3);
    const QChar fill = match.hasCaptured(1) ? match.captured(1).front() : zeros ? u'0' : u' ';
    const QString align = match.hasCaptured(2) ? match.captured(2) : number ? u">"_s : u"<"_s;
    const qsizetype missing = std::max<qsizetype>(0, match.captured(4).toInt() - text.size());
    const qsizetype before = align == u">"_s ? missing : align == u"^"_s ? missing / 2 : 0;
    return QString(before, fill) + text + QString(missing - before, fill);
}

// Fills in a replacement such as "\2 - \g<name>" for a match
std::optional<QString> filled(const QString &replacement, const QRegularExpressionMatch &match)
{
    static const QRegularExpression escape(uR"(\\(?:g<(\w+)>|(\d{1,2})|(.)))"_s,
                                           QRegularExpression::DotMatchesEverythingOption);
    const auto group = [&](const QString &name) -> std::optional<QString> {
        bool isNumber = false;
        const int number = name.toInt(&isNumber);
        const int index = isNumber ? number : int(match.regularExpression().namedCaptureGroups().indexOf(name));
        if (index < 0 || index > match.regularExpression().captureCount())
            return std::nullopt;
        return match.captured(index);
    };
    QString result;
    qsizetype end = 0;
    for (const QRegularExpressionMatch &part : escape.globalMatch(replacement)) {
        result += QStringView(replacement).sliced(end, part.capturedStart() - end);
        end = part.capturedEnd();
        if (part.hasCaptured(3)) {
            const QChar letter = part.captured(3).front();
            const qsizetype known = u"\\ntr"_s.indexOf(letter);
            if (known < 0 && letter.isLetter())
                return std::nullopt;
            result += known < 0 ? u'\\' + QString(letter) : QString(u"\\\n\t\r"_s[known]);
            continue;
        }
        const auto value = group(part.captured(1) + part.captured(2));
        if (!value)
            return std::nullopt;
        result += *value;
    }
    return result + QStringView(replacement).sliced(end);
}

} // namespace

std::optional<QString> text::format(const QString &pattern, const QVariantMap &values)
{
    QString result;
    for (qsizetype at = 0; at < pattern.size(); ++at) {
        const QChar letter = pattern[at];
        if (letter != u'{' && letter != u'}') {
            result += letter;
            continue;
        }
        if (pattern.sliced(at + 1).startsWith(letter)) {
            result += letter;
            ++at;
            continue;
        }
        const qsizetype end = pattern.indexOf(u'}', at);
        if (letter == u'}' || end < 0)
            return std::nullopt;
        const QString field = pattern.sliced(at + 1, end - at - 1);
        const auto value = look(field.section(u':', 0, 0), values);
        const auto text = value ? shown(*value, field.section(u':', 1)) : std::nullopt;
        if (!text)
            return std::nullopt;
        result += *text;
        at = end;
    }
    return result;
}

std::optional<QString> text::replaceMatches(const QString &text, const QString &pattern, const QString &replacement)
{
    static QSet<QString> reported;
    const auto wrong = [&](const QString &problem) -> std::optional<QString> {
        if (!reported.contains(pattern + replacement)) {
            reported.insert(pattern + replacement);
            qWarning().noquote() << u"Invalid regex pattern '%1' or replacement '%2': %3"_s.arg(pattern, replacement,
                                                                                                problem);
        }
        return std::nullopt;
    };
    const QRegularExpression expression(pattern, QRegularExpression::UseUnicodePropertiesOption);
    if (!expression.isValid())
        return wrong(expression.errorString());
    QString result;
    qsizetype end = 0;
    bool any = false;
    for (const QRegularExpressionMatch &match : expression.globalMatch(text)) {
        const auto part = filled(replacement, match);
        if (!part)
            return wrong(u"it names a group that isn't there, or has an unknown escape"_s);
        any = true;
        result += QStringView(text).sliced(end, match.capturedStart() - end);
        result += *part;
        end = match.capturedEnd();
    }
    return any ? std::optional(result + QStringView(text).sliced(end)) : std::nullopt;
}

QString text::titleCase(const QString &text)
{
    QString result = text.toLower();
    bool inWord = false;
    for (QChar &letter : result) {
        if (!inWord)
            letter = letter.toTitleCase();
        inWord = letter.isLetter();
    }
    return result;
}

QString text::sentenceCase(const QString &text)
{
    QString result = text.toLower();
    if (!result.isEmpty())
        result.front() = result.front().toTitleCase();
    return result;
}
