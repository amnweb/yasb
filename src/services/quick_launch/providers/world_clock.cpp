#include "core/json_file.h"
#include "services/clock/cities.h"
#include "services/quick_launch/providers/providers.h"

#include <QDateTime>
#include <QLocale>
#include <QTimeZone>

namespace {

const QStringList FIRST_CITIES{u"New York"_s, u"London"_s,    u"Paris"_s,       u"Berlin"_s,
                               u"Tokyo"_s,    u"Shanghai"_s,  u"Sydney"_s,      u"Dubai"_s,
                               u"Mumbai"_s,   u"São Paulo"_s, u"Los Angeles"_s, u"Singapore"_s};

// For example UTC+5:30 or UTC-8
QString offsetFromUtc(int minutes)
{
    const int distance = std::abs(minutes);
    const QString hours = u"UTC%1%2"_s.arg(minutes < 0 ? u'-' : u'+').arg(distance / 60);
    return distance % 60 == 0 ? hours : hours + u":%1"_s.arg(distance % 60, 2, 10, u'0');
}

// For example 5h ahead or 3h 30m behind
QString offsetFromHere(int minutes)
{
    if (minutes == 0)
        return u"same as local"_s;
    const int distance = std::abs(minutes);
    const QString hours = u"%1h "_s.arg(distance / 60);
    return hours + (distance % 60 == 0 ? QString() : u"%1m "_s.arg(distance % 60))
           + (minutes > 0 ? u"ahead"_s : u"behind"_s);
}

class WorldClock : public Provider
{
public:
    explicit WorldClock(const ProviderSettings &settings)
        : Provider(settings)
    {
        for (const QJsonValue &pin : readJsonArray(FILE)) {
            if (!zoneOf(pin.toString()).isEmpty())
                m_pinned.append(pin.toString());
        }
    }

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        QList<SearchResult> pinned, others;
        if (text.isEmpty()) {
            for (const QString &city : m_pinned.isEmpty() ? FIRST_CITIES : m_pinned)
                pinned.append(row({city, zoneOf(city)}));
            return pinned;
        }
        for (const City &city : cities()) {
            if (city.name.contains(text, Qt::CaseInsensitive) || city.zone.contains(text, Qt::CaseInsensitive))
                (m_pinned.contains(city.name) ? pinned : others).append(row(city));
        }
        return pinned + others;
    }

    Outcome open(const SearchResult &result) override
    {
        copy(result.data[u"text"_s].toString());
        return Close;
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        if (action == u"copy") {
            copy(result.data[u"text"_s].toString());
            return Stay;
        }
        const QString city = result.data[u"city"_s].toString();
        if (!m_pinned.removeOne(city))
            m_pinned.append(city);
        writeJson(FILE, QJsonDocument(QJsonArray::fromStringList(m_pinned)));
        return Refresh;
    }

private:
    SearchResult row(const City &city) const
    {
        const QDateTime here = QDateTime::currentDateTime(), there = here.toTimeZone(QTimeZone(city.zone.toUtf8()));
        const QString time = QLocale::c().toString(there, u"h:mm AP"_s);
        const QString date = QLocale::c().toString(there, u"ddd, MMM dd"_s);
        const QString utc = offsetFromUtc(there.offsetFromUtc() / 60);
        const QString ahead = offsetFromHere((there.offsetFromUtc() - here.offsetFromUtc()) / 60);
        const bool pinned = m_pinned.contains(city.name);
        return {.title = u"%1 - %2"_s.arg(city.name, time),
                .description = u"%1 - %2 (%3)%4"_s.arg(date, utc, ahead, pinned ? u" - pinned"_s : QString()),
                .icon = quickLaunchIcon(u"clock"_s),
                .data = {{u"city"_s, city.name}, {u"text"_s, u"%1: %2, %3 (%4)"_s.arg(city.name, time, date, utc)}},
                .actions = {{u"copy"_s, u"Copy time"_s}, {u"toggle_pin"_s, pinned ? u"Unpin city"_s : u"Pin city"_s}}};
    }

    const QString FILE = paths::appData(u"services/quick_launch/world_clock_pins.json"_s);
    QStringList m_pinned;
};

} // namespace

Provider *makeWorldClock(const ProviderSettings &settings)
{
    return new WorldClock(settings);
}
