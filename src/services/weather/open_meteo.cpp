#include "services/weather/open_meteo.h"

#include "services/common/http.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QUrlQuery>

namespace {

using openmeteo::Answer;
using openmeteo::Field;

constexpr int TIMEOUT = 20'000;
constexpr int MIN_LETTERS = 2;
// The results are filtered by the region after the comma, so request many of them
constexpr int SEARCH_COUNT = 100;
constexpr int MAX_RESULTS = 20;

constexpr Field<WeatherNow> CURRENT[] = {
    {u"temperature", u"temperature_2m", &WeatherNow::temperature},
    {u"feelsLike", u"apparent_temperature", &WeatherNow::feelsLike},
    {u"humidity", u"relative_humidity_2m", &WeatherNow::humidity},
    {u"isDay", u"is_day"},
    {u"precipitation", u"precipitation", &WeatherNow::precipitation},
    {u"rain", u"rain", &WeatherNow::rain},
    {u"showers", u"showers", &WeatherNow::showers},
    {u"snowfall", u"snowfall", &WeatherNow::snowfall},
    {u"weatherCode", u"weather_code", &WeatherNow::weatherCode},
    {u"cloudCover", u"cloud_cover", &WeatherNow::cloudCover},
    {u"pressure", u"pressure_msl", &WeatherNow::pressure},
    {u"windSpeed", u"wind_speed_10m", &WeatherNow::windSpeed},
    {u"windDirection", u"wind_direction_10m", &WeatherNow::windDirection},
    {u"windGusts", u"wind_gusts_10m", &WeatherNow::windGusts},
};
constexpr Field<WeatherHour> HOURLY[] = {
    {u"temperature", u"temperature_2m", &WeatherHour::temperature},
    {u"feelsLike", u"apparent_temperature", &WeatherHour::feelsLike},
    {u"humidity", u"relative_humidity_2m", &WeatherHour::humidity},
    {u"dewPoint", u"dew_point_2m", &WeatherHour::dewPoint},
    {u"precipitationChance", u"precipitation_probability", &WeatherHour::precipitationChance},
    {u"precipitation", u"precipitation", &WeatherHour::precipitation},
    {u"rain", u"rain", &WeatherHour::rain},
    {u"showers", u"showers", &WeatherHour::showers},
    {u"snowfall", u"snowfall", &WeatherHour::snowfall},
    {u"weatherCode", u"weather_code", &WeatherHour::weatherCode},
    {u"cloudCover", u"cloud_cover", &WeatherHour::cloudCover},
    {u"pressure", u"pressure_msl", &WeatherHour::pressure},
    {u"visibility", u"visibility", &WeatherHour::visibility},
    {u"windSpeed", u"wind_speed_10m", &WeatherHour::windSpeed},
    {u"windDirection", u"wind_direction_10m", &WeatherHour::windDirection},
    {u"windGusts", u"wind_gusts_10m", &WeatherHour::windGusts},
    {u"uvIndex", u"uv_index", &WeatherHour::uvIndex},
    {u"isDay", u"is_day"},
};
constexpr Field<WeatherDay> DAILY[] = {
    {u"weatherCode", u"weather_code", &WeatherDay::weatherCode},
    {u"high", u"temperature_2m_max", &WeatherDay::high},
    {u"low", u"temperature_2m_min", &WeatherDay::low},
    {u"feelsLikeHigh", u"apparent_temperature_max", &WeatherDay::feelsLikeHigh},
    {u"feelsLikeLow", u"apparent_temperature_min", &WeatherDay::feelsLikeLow},
    {u"sunrise", u"sunrise"},
    {u"sunset", u"sunset"},
    {u"daylight", u"daylight_duration", &WeatherDay::daylight},
    {u"uvIndex", u"uv_index_max", &WeatherDay::uvIndex},
    {u"precipitation", u"precipitation_sum", &WeatherDay::precipitation},
    {u"rain", u"rain_sum", &WeatherDay::rain},
    {u"showers", u"showers_sum", &WeatherDay::showers},
    {u"snowfall", u"snowfall_sum", &WeatherDay::snowfall},
    {u"precipitationHours", u"precipitation_hours", &WeatherDay::precipitationHours},
    {u"precipitationChance", u"precipitation_probability_max", &WeatherDay::precipitationChance},
    {u"windSpeed", u"wind_speed_10m_max", &WeatherDay::windSpeed},
    {u"windGusts", u"wind_gusts_10m_max", &WeatherDay::windGusts},
    {u"windDirection", u"wind_direction_10m_dominant", &WeatherDay::windDirection},
};

QString forecastServer = u"https://api.open-meteo.com"_s;
QString searchServer = u"https://geocoding-api.open-meteo.com"_s;

template<typename T, size_t COUNT>
QString sources(const Field<T> (&fields)[COUNT])
{
    QStringList names;
    for (const Field<T> &field : fields)
        names.append(QString(field.source));
    return names.join(u',');
}

QString exact(double number)
{
    return QString::number(number, 'g', QLocale::FloatingPointShortest);
}

Answer read(const http::Reply &reply)
{
    const QJsonDocument document = QJsonDocument::fromJson(reply.body);
    if (reply.error.isEmpty()) {
        if (document.isObject())
            return {document.object(), {}};
        return {{}, u"Open-Meteo sent an answer YASB could not read."_s};
    }
    const QString reason = document.object().value(u"reason"_s).toString();
    qWarning().noquote() << "Open-Meteo request failed:"
                         << (reply.status == 0 ? reply.error : u"HTTP %1 %2"_s.arg(reply.status).arg(reason).trimmed());
    if (!reason.isEmpty())
        return {{}, u"Open-Meteo: "_s + reason};
    if (reply.status != 0)
        return {{}, u"Open-Meteo returned HTTP %1."_s.arg(reply.status)};
    return {{}, u"Could not connect to Open-Meteo."_s};
}

void get(QObject *owner, const QString &address, const QUrlQuery &query, openmeteo::Done done)
{
    QUrl url(address);
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setTransferTimeout(TIMEOUT);
    http::send(owner, "GET", request, {}, [done = std::move(done)](const http::Reply &reply) { done(read(reply)); });
}

// Converts to lowercase and removes accents, so that "Zurich" matches "Zürich"
QString folded(const QString &text)
{
    QString plain = text.normalized(QString::NormalizationForm_KD);
    plain.removeIf([](QChar character) { return character.combiningClass() != 0; });
    return plain.toCaseFolded();
}

bool isIn(const QJsonObject &place, const QString &region)
{
    return region.isEmpty()
           || std::ranges::any_of(
               QStringList{u"admin3"_s, u"admin2"_s, u"admin1"_s, u"country"_s, u"country_code"_s},
               [&](const QString &field) { return folded(place[field].toString()).startsWith(region); });
}

QString nameIn(const QString &text)
{
    return text.section(u',', 0, 0).trimmed();
}

} // namespace

std::span<const Field<WeatherNow>> openmeteo::currentFields()
{
    return CURRENT;
}

std::span<const Field<WeatherHour>> openmeteo::hourlyFields()
{
    return HOURLY;
}

std::span<const Field<WeatherDay>> openmeteo::dailyFields()
{
    return DAILY;
}

void openmeteo::setServer(const QString &url)
{
    forecastServer = searchServer = url;
}

void openmeteo::fetchForecast(QObject *owner, const WeatherPlace &place, const QString &units, int days, Done done)
{
    const bool imperial = units == u"imperial";
    const QUrlQuery query{{u"latitude"_s, exact(place.latitude)},
                          {u"longitude"_s, exact(place.longitude)},
                          {u"current"_s, sources(CURRENT)},
                          {u"hourly"_s, sources(HOURLY)},
                          {u"daily"_s, sources(DAILY)},
                          {u"timezone"_s, u"auto"_s},
                          {u"forecast_days"_s, QString::number(days)},
                          {u"temperature_unit"_s, imperial ? u"fahrenheit"_s : u"celsius"_s},
                          {u"wind_speed_unit"_s, imperial ? u"mph"_s : u"kmh"_s},
                          {u"precipitation_unit"_s, imperial ? u"inch"_s : u"mm"_s}};
    get(owner, forecastServer + u"/v1/forecast"_s, query, [done = std::move(done)](Answer answer) {
        const auto has = [&](const QString &part) { return answer.data[part].isObject(); };
        if (answer.error.isEmpty() && !(has(u"current"_s) && has(u"hourly"_s) && has(u"daily"_s)))
            answer.error = u"Open-Meteo sent an incomplete forecast."_s;
        done(answer);
    });
}

bool openmeteo::canSearch(const QString &text)
{
    return nameIn(text).size() >= MIN_LETTERS;
}

void openmeteo::search(QObject *owner, const QString &text,
                       std::function<void(const QList<WeatherPlace> &, const QString &)> done)
{
    const QString region = folded(text.section(u',', 1).trimmed());
    const QString language = QLocale::system().name().section(u'_', 0, 0).toLower();
    const QUrlQuery query{{u"name"_s, QString::fromLatin1(QUrl::toPercentEncoding(nameIn(text)))},
                          {u"count"_s, QString::number(SEARCH_COUNT)},
                          {u"language"_s, language},
                          {u"format"_s, u"json"_s}};
    get(owner, searchServer + u"/v1/search"_s, query, [region, done = std::move(done)](const Answer &answer) {
        QList<WeatherPlace> places;
        for (const QJsonValue &result : answer.data[u"results"_s].toArray()) {
            const auto place = WeatherPlace::from(result.toObject().toVariantMap());
            if (place && isIn(result.toObject(), region) && places.size() < MAX_RESULTS)
                places.append(*place);
        }
        done(places, answer.error);
    });
}
