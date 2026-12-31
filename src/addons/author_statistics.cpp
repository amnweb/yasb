#include "addons/author_statistics.h"

namespace {

struct Day
{
    QDate date;
    int installs = 0;
    int updates = 0;

    QVariantMap toMap() const
    {
        return {{u"date"_s, date.toString(Qt::ISODate)}, {u"installs"_s, installs}, {u"updates"_s, updates}};
    }
};

// Adds up the counts of all addons for each day of the given number of days, which end with last
QList<Day> daysOf(const QList<QJsonObject> &counts, QDate last, int number)
{
    QList<Day> days;
    for (QDate date = last.addDays(1 - number); date <= last; date = date.addDays(1)) {
        Day day{date};
        for (const QJsonObject &addon : counts) {
            const QJsonValue found = addon[u"days"_s][date.toString(Qt::ISODate)];
            day.installs += found[u"installs"_s].toInt();
            day.updates += found[u"updates"_s].toInt();
        }
        days.append(day);
    }
    return days;
}

QList<Day> weeksOf(const QList<QJsonObject> &counts, QDate last, int number)
{
    QList<Day> weeks;
    const QList<Day> days = daysOf(counts, last, 7 * number);
    for (qsizetype index = 0; index < days.size(); ++index) {
        if (index % 7 == 0)
            weeks.append(Day());
        weeks.last().date = days[index].date;
        weeks.last().installs += days[index].installs;
        weeks.last().updates += days[index].updates;
    }
    return weeks;
}

int installsOf(const QList<Day> &days)
{
    return std::accumulate(days.begin(), days.end(), 0, [](int sum, const Day &day) { return sum + day.installs; });
}

QVariantList toList(const QList<Day> &days)
{
    QVariantList list;
    for (const Day &day : days)
        list.append(day.toMap());
    return list;
}

int total(const QList<QJsonObject> &counts, const QString &name)
{
    int sum = 0;
    for (const QJsonObject &addon : counts)
        sum += addon[name].toInt();
    return sum;
}

} // namespace

QVariantMap addons::authorStatistics(const QString &author, const QVariantList &addons, const QJsonObject &stats)
{
    const QDate today = QDate::fromString(stats[u"updated"_s].toString().first(10), Qt::ISODate);
    const QJsonObject all = stats[u"addons"_s].toObject();
    const auto monthOf = [&](const QString &id) { return installsOf(daysOf({all[id].toObject()}, today, 30)); };
    QList<int> months;
    for (const QVariant &addon : addons)
        months.append(monthOf(addon.toMap()[u"id"_s].toString()));

    QVariantList rows;
    QList<QJsonObject> own;
    for (qsizetype index = 0; index < addons.size(); ++index) {
        QVariantMap row = addons[index].toMap();
        if (row[u"author"_s] != author)
            continue;
        const QJsonObject counts = all[row[u"id"_s].toString()].toObject();
        own.append(counts);
        // The rank among all addons installed this month. If two have the same count, the first one in the list ranks
        // higher.
        const int month = months[index];
        const auto ahead = std::ranges::count_if(months, [month](int other) { return other > month; })
                           + std::count(months.begin(), months.begin() + index, month);
        // Leave out today, because it isn't over yet
        const QList<Day> trend = daysOf({counts}, today.addDays(-1), 14);
        int before = 0, lately = 0;
        for (qsizetype day = 0; day < trend.size(); ++day)
            (day < 7 ? before : lately) += trend[day].installs + trend[day].updates;
        row.insert(u"installs"_s, counts[u"installs"_s].toInt());
        row.insert(u"updates"_s, counts[u"updates"_s].toInt());
        row.insert(u"place"_s, month > 0 ? int(ahead) + 1 : 0);
        row.insert(u"trend"_s, toList(trend));
        row.insert(u"falling"_s, lately < before);
        rows.append(row);
    }
    const QList<Day> days = daysOf(own, today, 30);
    return {{u"installs"_s, total(own, u"installs"_s)},
            {u"updates"_s, total(own, u"updates"_s)},
            {u"week"_s, installsOf(days.last(7))},
            {u"month"_s, installsOf(days)},
            {u"addons"_s, rows},
            {u"days"_s, toList(days)},
            {u"weeks"_s, toList(weeksOf(own, today, 13))}};
}
