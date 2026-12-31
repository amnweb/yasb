#include "services/quick_launch/fuzzy.h"

#include <QRegularExpression>

namespace {

QString initialsOf(const QString &name)
{
    QString initials;
    for (qsizetype i = 0; i < name.size(); ++i) {
        const bool startsWord = i == 0 || (name[i].isUpper() && !name[i - 1].isUpper())
                                || (name[i - 1] == u' ' && name[i] != u' ');
        if (startsWord)
            initials.append(name[i].toLower());
    }
    return initials;
}

bool hasLettersInOrder(const QString &query, const QString &name)
{
    qsizetype found = 0;
    for (const QChar letter : name) {
        if (found < query.size() && letter == query[found])
            ++found;
    }
    return found == query.size();
}

} // namespace

std::optional<int> fuzzyScore(const QString &query, const QString &name)
{
    if (query.isEmpty())
        return 0;
    if (name.isEmpty())
        return std::nullopt;
    const QString wanted = query.toLower(), text = name.toLower(), initials = initialsOf(name);
    if (initials.startsWith(wanted))
        return wanted == initials ? 6 : 5;
    if (text.startsWith(wanted))
        return 4;
    const auto words = QStringView(text).split(u' ', Qt::SkipEmptyParts);
    if (std::ranges::any_of(words, [&](QStringView word) { return word.startsWith(wanted); }))
        return 3;
    if (text.contains(wanted))
        return 2;
    if (hasLettersInOrder(wanted, text))
        return 1;
    return std::nullopt;
}

QString splitCamelCase(const QString &name)
{
    static const QRegularExpression boundary(u"(?<=[a-z])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])"_s);
    return QString(name).replace(boundary, u" "_s);
}
