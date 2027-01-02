#include "addons/author_statistics.h"

using addons::InstallCount;

namespace {

// Adds up the counts of all addons for each day of the given number of days, which end with last
QList<InstallCount> daysOf(const QList<QJsonObject> &counts, QDate last, int number)
{
    QList<InstallCount> days;
    for (QDate date = last.addDays(1 - number); date <= last; date = date.addDays(1)) {
        InstallCount day{.date = date};
        for (const QJsonObject &addon : counts) {
            const QJsonValue found = addon[u"days"_s][date.toString(Qt::ISODate)];
            day.installs += found[u"installs"_s].toInt();
            day.updates += found[u"updates"_s].toInt();
        }
        days.append(day);
    }
    return days;
}

QList<InstallCount> weeksOf(const QList<QJsonObject> &counts, QDate last, int number)
{
    QList<InstallCount> weeks;
    const QList<InstallCount> days = daysOf(counts, last, 7 * number);
    for (qsizetype index = 0; index < days.size(); ++index) {
        if (index % 7 == 0)
            weeks.append(InstallCount());
        weeks.last().date = days[index].date;
        weeks.last().installs += days[index].installs;
        weeks.last().updates += days[index].updates;
    }
    return weeks;
}

int installsOf(const QList<InstallCount> &days)
{
    return std::accumulate(days.begin(), days.end(), 0,
                           [](int sum, const InstallCount &day) { return sum + day.installs; });
}

int total(const QList<QJsonObject> &counts, const QString &name)
{
    int sum = 0;
    for (const QJsonObject &addon : counts)
        sum += addon[name].toInt();
    return sum;
}

} // namespace

addons::AuthorStatistics addons::authorStatistics(const QString &author, const QList<Addon> &all,
                                                  const QJsonObject &counts)
{
    const QDate today = QDate::fromString(counts[u"updated"_s].toString().first(10), Qt::ISODate);
    const QJsonObject countsOfAll = counts[u"addons"_s].toObject();
    QList<int> months;
    for (const Addon &addon : all)
        months.append(installsOf(daysOf({countsOfAll[addon.id].toObject()}, today, 30)));

    AuthorStatistics found;
    QList<QJsonObject> own;
    for (qsizetype index = 0; index < all.size(); ++index) {
        if (all[index].author != author)
            continue;
        const QJsonObject ownCounts = countsOfAll[all[index].id].toObject();
        own.append(ownCounts);
        // If two have the same count, the first one in the list ranks higher
        const int month = months[index];
        const auto ahead = std::ranges::count_if(months, [month](int other) { return other > month; })
                           + std::count(months.begin(), months.begin() + index, month);
        AuthorAddon addon{all[index]};
        addon.installs = ownCounts[u"installs"_s].toInt();
        addon.updates = ownCounts[u"updates"_s].toInt();
        addon.place = month > 0 ? int(ahead) + 1 : 0;
        // Leave out today, because it isn't over yet
        addon.trend = daysOf({ownCounts}, today.addDays(-1), 14);
        int before = 0, lately = 0;
        for (qsizetype day = 0; day < addon.trend.size(); ++day)
            (day < 7 ? before : lately) += addon.trend[day].installs + addon.trend[day].updates;
        addon.isFalling = lately < before;
        found.addons.append(addon);
    }
    found.installs = total(own, u"installs"_s);
    found.updates = total(own, u"updates"_s);
    found.days = daysOf(own, today, 30);
    found.weeks = weeksOf(own, today, 13);
    found.week = installsOf(found.days.last(7));
    found.month = installsOf(found.days);
    return found;
}
