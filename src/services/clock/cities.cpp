#include "services/clock/cities.h"

#include "core/json_file.h"

#include <QCoreApplication>

namespace {

struct Entry
{
    const char *name;
    const char *zone;
};
constexpr Entry CITIES[] = {
    {"New York", "America/New_York"},
    {"Los Angeles", "America/Los_Angeles"},
    {"Chicago", "America/Chicago"},
    {"Denver", "America/Denver"},
    {"Phoenix", "America/Phoenix"},
    {"Houston", "America/Chicago"},
    {"Miami", "America/New_York"},
    {"Seattle", "America/Los_Angeles"},
    {"San Francisco", "America/Los_Angeles"},
    {"Boston", "America/New_York"},
    {"Atlanta", "America/New_York"},
    {"Dallas", "America/Chicago"},
    {"Detroit", "America/Detroit"},
    {"Minneapolis", "America/Chicago"},
    {"Washington DC", "America/New_York"},
    {"Philadelphia", "America/New_York"},
    {"Toronto", "America/Toronto"},
    {"Montreal", "America/Toronto"},
    {"Vancouver", "America/Vancouver"},
    {"Calgary", "America/Edmonton"},
    {"Edmonton", "America/Edmonton"},
    {"Ottawa", "America/Toronto"},
    {"Winnipeg", "America/Winnipeg"},
    {"Honolulu", "Pacific/Honolulu"},
    {"Anchorage", "America/Anchorage"},
    {"Mexico City", "America/Mexico_City"},
    {"Cancun", "America/Cancun"},
    {"Havana", "America/Havana"},
    {"Panama City", "America/Panama"},
    {"San Juan", "America/Puerto_Rico"},
    {"Kingston", "America/Jamaica"},
    {"São Paulo", "America/Sao_Paulo"},
    {"Rio de Janeiro", "America/Sao_Paulo"},
    {"Buenos Aires", "America/Argentina/Buenos_Aires"},
    {"Lima", "America/Lima"},
    {"Bogota", "America/Bogota"},
    {"Santiago", "America/Santiago"},
    {"Caracas", "America/Caracas"},
    {"Quito", "America/Guayaquil"},
    {"Montevideo", "America/Montevideo"},
    {"Asuncion", "America/Asuncion"},
    {"La Paz", "America/La_Paz"},
    {"London", "Europe/London"},
    {"Paris", "Europe/Paris"},
    {"Berlin", "Europe/Berlin"},
    {"Madrid", "Europe/Madrid"},
    {"Barcelona", "Europe/Madrid"},
    {"Rome", "Europe/Rome"},
    {"Milan", "Europe/Rome"},
    {"Amsterdam", "Europe/Amsterdam"},
    {"Brussels", "Europe/Brussels"},
    {"Zurich", "Europe/Zurich"},
    {"Geneva", "Europe/Zurich"},
    {"Vienna", "Europe/Vienna"},
    {"Lisbon", "Europe/Lisbon"},
    {"Dublin", "Europe/Dublin"},
    {"Edinburgh", "Europe/London"},
    {"Manchester", "Europe/London"},
    {"Munich", "Europe/Berlin"},
    {"Frankfurt", "Europe/Berlin"},
    {"Hamburg", "Europe/Berlin"},
    {"Luxembourg", "Europe/Luxembourg"},
    {"Stockholm", "Europe/Stockholm"},
    {"Oslo", "Europe/Oslo"},
    {"Copenhagen", "Europe/Copenhagen"},
    {"Helsinki", "Europe/Helsinki"},
    {"Reykjavik", "Atlantic/Reykjavik"},
    {"Warsaw", "Europe/Warsaw"},
    {"Prague", "Europe/Prague"},
    {"Budapest", "Europe/Budapest"},
    {"Bucharest", "Europe/Bucharest"},
    {"Sofia", "Europe/Sofia"},
    {"Belgrade", "Europe/Belgrade"},
    {"Zagreb", "Europe/Zagreb"},
    {"Athens", "Europe/Athens"},
    {"Istanbul", "Europe/Istanbul"},
    {"Moscow", "Europe/Moscow"},
    {"Saint Petersburg", "Europe/Moscow"},
    {"Kyiv", "Europe/Kyiv"},
    {"Minsk", "Europe/Minsk"},
    {"Tallinn", "Europe/Tallinn"},
    {"Riga", "Europe/Riga"},
    {"Vilnius", "Europe/Vilnius"},
    {"Tokyo", "Asia/Tokyo"},
    {"Osaka", "Asia/Tokyo"},
    {"Shanghai", "Asia/Shanghai"},
    {"Beijing", "Asia/Shanghai"},
    {"Shenzhen", "Asia/Shanghai"},
    {"Guangzhou", "Asia/Shanghai"},
    {"Hong Kong", "Asia/Hong_Kong"},
    {"Macau", "Asia/Macau"},
    {"Taipei", "Asia/Taipei"},
    {"Seoul", "Asia/Seoul"},
    {"Busan", "Asia/Seoul"},
    {"Ulaanbaatar", "Asia/Ulaanbaatar"},
    {"Singapore", "Asia/Singapore"},
    {"Bangkok", "Asia/Bangkok"},
    {"Jakarta", "Asia/Jakarta"},
    {"Kuala Lumpur", "Asia/Kuala_Lumpur"},
    {"Manila", "Asia/Manila"},
    {"Hanoi", "Asia/Ho_Chi_Minh"},
    {"Ho Chi Minh", "Asia/Ho_Chi_Minh"},
    {"Phnom Penh", "Asia/Phnom_Penh"},
    {"Yangon", "Asia/Yangon"},
    {"Mumbai", "Asia/Kolkata"},
    {"Delhi", "Asia/Kolkata"},
    {"Bangalore", "Asia/Kolkata"},
    {"Kolkata", "Asia/Kolkata"},
    {"Chennai", "Asia/Kolkata"},
    {"Hyderabad", "Asia/Kolkata"},
    {"Karachi", "Asia/Karachi"},
    {"Lahore", "Asia/Karachi"},
    {"Islamabad", "Asia/Karachi"},
    {"Dhaka", "Asia/Dhaka"},
    {"Colombo", "Asia/Colombo"},
    {"Kathmandu", "Asia/Kathmandu"},
    {"Dubai", "Asia/Dubai"},
    {"Abu Dhabi", "Asia/Dubai"},
    {"Riyadh", "Asia/Riyadh"},
    {"Jeddah", "Asia/Riyadh"},
    {"Tehran", "Asia/Tehran"},
    {"Doha", "Asia/Qatar"},
    {"Kuwait City", "Asia/Kuwait"},
    {"Muscat", "Asia/Muscat"},
    {"Bahrain", "Asia/Bahrain"},
    {"Amman", "Asia/Amman"},
    {"Beirut", "Asia/Beirut"},
    {"Baghdad", "Asia/Baghdad"},
    {"Jerusalem", "Asia/Jerusalem"},
    {"Tel Aviv", "Asia/Jerusalem"},
    {"Baku", "Asia/Baku"},
    {"Tbilisi", "Asia/Tbilisi"},
    {"Yerevan", "Asia/Yerevan"},
    {"Tashkent", "Asia/Tashkent"},
    {"Almaty", "Asia/Almaty"},
    {"Nur-Sultan", "Asia/Almaty"},
    {"Sydney", "Australia/Sydney"},
    {"Melbourne", "Australia/Melbourne"},
    {"Brisbane", "Australia/Brisbane"},
    {"Perth", "Australia/Perth"},
    {"Adelaide", "Australia/Adelaide"},
    {"Darwin", "Australia/Darwin"},
    {"Hobart", "Australia/Hobart"},
    {"Auckland", "Pacific/Auckland"},
    {"Wellington", "Pacific/Auckland"},
    {"Fiji", "Pacific/Fiji"},
    {"Guam", "Pacific/Guam"},
    {"Samoa", "Pacific/Apia"},
    {"Cairo", "Africa/Cairo"},
    {"Lagos", "Africa/Lagos"},
    {"Nairobi", "Africa/Nairobi"},
    {"Johannesburg", "Africa/Johannesburg"},
    {"Cape Town", "Africa/Johannesburg"},
    {"Casablanca", "Africa/Casablanca"},
    {"Accra", "Africa/Accra"},
    {"Addis Ababa", "Africa/Addis_Ababa"},
    {"Dar es Salaam", "Africa/Dar_es_Salaam"},
    {"Kinshasa", "Africa/Kinshasa"},
    {"Algiers", "Africa/Algiers"},
    {"Tunis", "Africa/Tunis"},
    {"Khartoum", "Africa/Khartoum"},
    {"Dakar", "Africa/Dakar"},
    {"Kampala", "Africa/Kampala"},
    {"UTC", "UTC"},
};

QString file()
{
    return paths::appData(u"services/clock/cities.json"_s);
}

} // namespace

const QList<City> &cities()
{
    static const QList<City> cities = [] {
        QList<City> all;
        for (const Entry &entry : CITIES)
            all.append({QString::fromUtf8(entry.name), QString::fromLatin1(entry.zone)});
        return all;
    }();
    return cities;
}

QString zoneOf(const QString &city)
{
    const auto found = std::ranges::find(cities(), city, &City::name);
    return found == cities().end() ? QString() : found->zone;
}

SavedCities &SavedCities::instance()
{
    static QPointer<SavedCities> saved;
    if (saved == nullptr)
        saved = new SavedCities(qApp);
    return *saved;
}

SavedCities::SavedCities(QObject *parent)
    : QObject(parent)
{
    const QJsonObject data = readJson(file());
    for (const QJsonValue &name : data[u"cities"].toArray()) {
        if (!zoneOf(name.toString()).isEmpty())
            m_names.append(name.toString());
    }
    m_shown = data[u"shown"].toString();
}

void SavedCities::add(const QString &name)
{
    if (zoneOf(name).isEmpty() || m_names.contains(name))
        return;
    m_names.append(name);
    save();
}

void SavedCities::remove(const QString &name)
{
    m_names.removeAll(name);
    if (m_shown == name)
        m_shown.clear();
    save();
}

void SavedCities::show(const QString &name)
{
    m_shown = m_names.contains(name) ? name : QString();
    save();
}

void SavedCities::save()
{
    writeJson(file(), {{u"cities"_s, QJsonArray::fromStringList(m_names)}, {u"shown"_s, m_shown}});
    emit changed();
}
