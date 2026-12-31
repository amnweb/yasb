#include "services/clock/time_zones.h"

#include "services/clock/cities.h"

#include <QDateTime>
#include <QDebug>
#include <QLocale>
#include <QTimeZone>

namespace {

// Converts to lowercase and removes accents, so that "sao" matches São Paulo
QString plain(const QString &text)
{
    QString result;
    for (const QChar letter : text.toLower().normalized(QString::NormalizationForm_D)) {
        if (letter.category() != QChar::Mark_NonSpacing)
            result.append(letter);
    }
    return result;
}

QDateTime nowIn(const QString &zone)
{
    const QDateTime now = QDateTime::currentDateTime();
    if (zone.isEmpty() || zone == u"local"_s)
        return now;
    if (const QTimeZone timeZone(zone.toUtf8()); timeZone.isValid())
        return now.toTimeZone(timeZone);
    static QSet<QString> reported;
    if (!reported.contains(zone)) {
        reported.insert(zone);
        qWarning().noquote() << u"Unknown time zone '%1', showing local time instead"_s.arg(zone);
    }
    return now;
}

QVariantMap toMap(const City &city)
{
    return {{u"name"_s, city.name}, {u"zone"_s, city.zone}};
}

} // namespace

TimeZones::TimeZones(QObject *parent)
    : QObject(parent)
{
    connect(&SavedCities::instance(), &SavedCities::changed, this, &TimeZones::changed);
}

QVariantList TimeZones::cities() const
{
    QVariantList cities;
    for (const QString &name : SavedCities::instance().names())
        cities.append(toMap({name, zoneOf(name)}));
    return cities;
}

QString TimeZones::shownCity() const
{
    return SavedCities::instance().shown();
}

QString TimeZones::format(const QString &zone, const QString &pattern, const QString &locale)
{
    return (locale.isEmpty() ? QLocale() : QLocale(locale)).toString(nowIn(zone), pattern);
}

int TimeZones::minutesAhead(const QString &zone)
{
    return (nowIn(zone).offsetFromUtc() - QDateTime::currentDateTime().offsetFromUtc()) / 60;
}

QVariantList TimeZones::findCities(const QString &text)
{
    const QString wanted = plain(text.trimmed());
    QList<City> starting, containing;
    for (const City &city : ::cities()) {
        const QString name = plain(city.name);
        if (name.startsWith(wanted))
            starting.append(city);
        else if (name.contains(wanted) || city.zone.toLower().contains(wanted))
            containing.append(city);
    }
    QVariantList found;
    for (QList<City> *part : {&starting, &containing}) {
        std::ranges::sort(*part, {}, &City::name);
        for (const City &city : std::as_const(*part))
            found.append(toMap(city));
    }
    return found;
}

void TimeZones::addCity(const QString &name)
{
    SavedCities::instance().add(name);
}

void TimeZones::removeCity(const QString &name)
{
    SavedCities::instance().remove(name);
}

void TimeZones::showCity(const QString &name)
{
    SavedCities::instance().show(name);
}
