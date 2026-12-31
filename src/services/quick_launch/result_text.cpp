#include "services/quick_launch/result_text.h"

#include <QLocale>

QString grouped(double value, int decimals)
{
    static const QLocale english(QLocale::English, QLocale::UnitedStates);
    return english.toString(value, 'f', decimals);
}

QString withoutZeros(QString number)
{
    if (!number.contains(u'.'))
        return number;
    while (number.endsWith(u'0'))
        number.chop(1);
    if (number.endsWith(u'.'))
        number.chop(1);
    return number;
}

QString sizeText(qint64 bytes)
{
    static const QStringList units{u"B"_s, u"KB"_s, u"MB"_s, u"GB"_s, u"TB"_s, u"PB"_s};
    double size = double(bytes);
    int unit = 0;
    for (; size >= 1024 && unit < units.size() - 1; ++unit)
        size /= 1024;
    return QString::number(size, 'f', unit == 0 ? 0 : 1) + u' ' + units[unit];
}

QString timeAgo(const QDateTime &time)
{
    const qint64 minutes = time.secsTo(QDateTime::currentDateTimeUtc()) / 60, days = minutes / (24 * 60);
    if (minutes < 1)
        return u"just now"_s;
    if (minutes < 60)
        return u"%1m ago"_s.arg(minutes);
    if (days < 1)
        return u"%1h ago"_s.arg(minutes / 60);
    if (days < 30)
        return days == 1 ? u"1 day ago"_s : u"%1 days ago"_s.arg(days);
    return QLocale::c().toString(time.toLocalTime(), u"MMM dd, yyyy"_s);
}

QList<SearchResult> toolRows(const QList<Tool> &tools, const QString &icon, const QString &text)
{
    QList<SearchResult> rows;
    for (const Tool &tool : tools) {
        const bool found = std::ranges::any_of(
            std::array{tool.id, tool.name, tool.description},
            [&](const QString &part) { return part.contains(text, Qt::CaseInsensitive); });
        if (found)
            rows.append({.title = tool.name, .description = tool.description, .icon = icon, .query = tool.id + u' '});
    }
    return rows;
}

std::pair<QString, QString> splitCommand(const QString &text)
{
    const QString line = text.trimmed();
    qsizetype end = 0;
    while (end < line.size() && !line[end].isSpace())
        ++end;
    return {line.first(end).toLower(), line.sliced(end).trimmed()};
}
