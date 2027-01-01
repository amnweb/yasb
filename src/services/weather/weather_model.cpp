#include "services/weather/weather_model.h"

#include "services/weather/open_meteo.h"
#include "services/weather/weather_codes.h"

#include <QDateTime>
#include <QJsonArray>
#include <QLocale>

#include <cmath>

using openmeteo::Field;

namespace {

const QString NONE = u"--"_s;
constexpr int UPCOMING_HOURS = 24;

WeatherNumber numberIn(const QJsonValue &value)
{
    return value.isDouble() ? WeatherNumber{value.toDouble()} : WeatherNumber();
}

// Always uses one decimal place, so that the width of the text doesn't change
QString decimal(double value)
{
    const QString text = QString::number(value, 'f', QLocale::FloatingPointShortest);
    return text.contains(u'.') ? text : text + u".0"_s;
}

// Rounds in the same way as Math.round() in QML
QString whole(double value)
{
    return QString::number(qint64(std::floor(value + 0.5)));
}

QString percent(const WeatherNumber &number)
{
    return number.value ? whole(*number.value) + u'%' : NONE;
}

class Reader
{
public:
    Reader(const QJsonObject &forecast, const WeatherStyle &style)
        : m_forecast(forecast)
        , m_style(style)
        , m_now(forecast[u"current"_s][u"time"_s].toString().left(13) + u":00"_s)
    {
        readUnits(u"daily_units"_s, openmeteo::dailyFields());
        readUnits(u"hourly_units"_s, openmeteo::hourlyFields());
        readUnits(u"current_units"_s, openmeteo::currentFields());
    }

    QVariantMap units() const { return m_units; }

    WeatherNow current() const
    {
        const QJsonObject source = m_forecast[u"current"_s].toObject();
        WeatherNow now;
        for (const auto &field : openmeteo::currentFields()) {
            if (field.number != nullptr)
                now.*field.number = numberIn(source[QString(field.source)]);
        }
        now.time = source[u"time"_s].toString();
        describe(now, source[u"is_day"_s]);
        return now;
    }

    QList<WeatherHour> hours() const
    {
        const QJsonObject source = m_forecast[u"hourly"_s].toObject();
        const QJsonArray times = source[u"time"_s].toArray(), isDay = source[u"is_day"_s].toArray();
        QList<WeatherHour> hours(times.size());
        readNumbers(hours, source, openmeteo::hourlyFields());
        for (qsizetype index = 0; index < hours.size(); ++index) {
            WeatherHour &hour = hours[index];
            hour.time = times[index].toString();
            hour.timeText = clock(hour.time);
            hour.isNow = hour.time == m_now;
            describe(hour, isDay.at(index));
            const int chance = int(hour.precipitationChance.value.value_or(0));
            const int code = codeOf(hour.weatherCode).value_or(-1);
            hour.rainChance = isRainCode(code) ? chance : 0;
            hour.snowChance = isSnowCode(code) ? chance : 0;
        }
        return hours;
    }

    QList<WeatherDay> days() const
    {
        const QJsonObject source = m_forecast[u"daily"_s].toObject();
        QList<WeatherDay> days(std::min(openmeteo::daysIn(m_forecast), m_style.days));
        readNumbers(days, source, openmeteo::dailyFields());
        for (qsizetype index = 0; index < days.size(); ++index) {
            WeatherDay &day = days[index];
            const WeatherCondition condition = weatherCondition(codeOf(day.weatherCode), true);
            day.date = source[u"time"_s][index].toString();
            day.weekday = QDate::fromString(day.date, Qt::ISODate).dayOfWeek() % 7;
            day.condition = condition.picture;
            day.text = condition.text;
            day.highText = temperature(day.high);
            day.lowText = temperature(day.low);
            day.feelsLikeHighText = temperature(day.feelsLikeHigh);
            day.feelsLikeLowText = temperature(day.feelsLikeLow);
            day.sunrise = source[u"sunrise"_s][index].toString();
            day.sunset = source[u"sunset"_s][index].toString();
            day.sunriseText = clock(day.sunrise);
            day.sunsetText = clock(day.sunset);
        }
        return days;
    }

    QList<WeatherHour> upcoming(const QList<WeatherHour> &hours) const
    {
        const auto start = std::ranges::find_if(hours, [&](const WeatherHour &hour) { return hour.time >= m_now; });
        return hours.mid(start - hours.begin(), UPCOMING_HOURS);
    }

    // For example 5.4 km/h. name is the one in units().
    QString amount(const WeatherNumber &number, const QString &name) const
    {
        const QString unit = m_units.value(name).toString();
        return number.value ? (decimal(*number.value) + u' ' + unit).trimmed() : NONE;
    }

private:
    static std::optional<int> codeOf(const WeatherNumber &number)
    {
        return number.value ? std::optional(int(*number.value)) : std::nullopt;
    }

    // The API has an array with the values of all rows for each field
    template<typename T>
    static void readNumbers(QList<T> &rows, const QJsonObject &source, std::span<const Field<T>> fields)
    {
        for (const Field<T> &field : fields) {
            if (field.number == nullptr)
                continue;
            const QJsonArray numbers = source[QString(field.source)].toArray();
            for (qsizetype index = 0; index < rows.size(); ++index)
                rows[index].*field.number = numberIn(numbers.at(index));
        }
    }

    void describe(WeatherNow &weather, const QJsonValue &isDay) const
    {
        weather.isDay = isDay.toInt(1) != 0;
        const WeatherCondition condition = weatherCondition(codeOf(weather.weatherCode), weather.isDay);
        weather.condition = condition.picture;
        weather.text = condition.text;
        weather.temperatureText = temperature(weather.temperature);
        weather.feelsLikeText = temperature(weather.feelsLike);
    }

    template<typename T>
    void readUnits(const QString &part, std::span<const Field<T>> fields)
    {
        const QJsonObject given = m_forecast[part].toObject();
        for (const Field<T> &field : fields) {
            if (!given.contains(QString(field.source)))
                continue;
            const QString unit = given[QString(field.source)].toString();
            m_units[QString(field.name)] = unit == u"mp/h" ? u"mph"_s : unit == u"inch" ? u"in"_s : unit;
        }
    }

    QString temperature(const WeatherNumber &number) const
    {
        if (!number.value)
            return NONE;
        return (m_style.hideDecimal ? whole(*number.value) : decimal(*number.value))
               + (m_style.units == u"imperial" ? u"°F"_s : u"°C"_s);
    }

    // Converts a time such as 2026-11-03T06:41 to 06:41 or 6:41 AM
    QString clock(const QString &moment) const
    {
        const QDateTime time = QDateTime::fromString(moment, Qt::ISODate);
        if (!time.isValid())
            return NONE;
        return time.time().toString(m_style.timeFormat == u"12h" ? u"h:mm AP"_s : u"HH:mm"_s);
    }

    const QJsonObject m_forecast;
    const WeatherStyle m_style;
    const QString m_now;
    QVariantMap m_units;
};

// Returns the highest chance of precipitation of all hours with rain or snowfall, depending on kind
WeatherNumber highestChance(const QList<WeatherHour> &hours, WeatherNumber WeatherHour::*kind)
{
    double highest = 0;
    for (const WeatherHour &hour : hours) {
        if ((hour.*kind).value.value_or(0) > 0)
            highest = std::max(highest, hour.precipitationChance.value.value_or(0));
    }
    return {highest};
}

} // namespace

int openmeteo::daysIn(const QJsonObject &forecast)
{
    return int(forecast[u"daily"_s][u"time"_s].toArray().size());
}

bool openmeteo::isComplete(const QJsonObject &forecast)
{
    const auto hasAll = [&](const QString &part, auto fields) {
        const QJsonObject series = forecast[part].toObject();
        return std::ranges::all_of(fields, [&](const auto &field) { return series.contains(QString(field.source)); });
    };
    return hasAll(u"current"_s, currentFields()) && hasAll(u"hourly"_s, hourlyFields())
           && hasAll(u"daily"_s, dailyFields());
}

WeatherModel WeatherModel::empty(const std::optional<WeatherPlace> &place)
{
    WeatherModel model;
    for (const QString &name :
         {u"temp"_s, u"feelslike"_s, u"min_temp"_s, u"max_temp"_s, u"humidity"_s, u"pressure"_s, u"precipitation"_s,
          u"precipitation_probability"_s, u"rain_chance"_s, u"snow_chance"_s, u"wind"_s, u"wind_dir"_s, u"cloud"_s,
          u"uv"_s, u"location"_s, u"condition_text"_s, u"is_day"_s, u"sunrise"_s, u"sunset"_s})
        model.values.insert(name, NONE);
    if (place)
        model.values[u"location"_s] = place->name;
    return model;
}

std::optional<WeatherModel> WeatherModel::from(const QJsonObject &forecast, const WeatherStyle &style,
                                               const WeatherPlace &place)
{
    const Reader reader(forecast, style);
    const QList<WeatherHour> hours = reader.hours();
    WeatherModel model;
    model.days = reader.days();
    if (hours.isEmpty() || model.days.isEmpty() || !forecast[u"current"_s][u"time"_s].isString())
        return std::nullopt;
    model.current = reader.current();
    model.upcoming = reader.upcoming(hours);
    model.unitLabels = reader.units();
    for (const WeatherDay &day : std::as_const(model.days)) {
        QList<WeatherHour> ofDay;
        std::ranges::copy_if(hours, std::back_inserter(ofDay),
                             [&](const WeatherHour &hour) { return hour.time.startsWith(day.date); });
        model.hours.append(ofDay);
    }

    const WeatherNow &now = model.current;
    const WeatherDay &today = model.days.first();
    const QList<WeatherHour> &todaysHours = model.hours.first();
    model.values = {
        {u"temp"_s, now.temperatureText},
        {u"feelslike"_s, now.feelsLikeText},
        {u"min_temp"_s, today.lowText},
        {u"max_temp"_s, today.highText},
        {u"humidity"_s, percent(now.humidity)},
        {u"pressure"_s, reader.amount(now.pressure, u"pressure"_s)},
        {u"precipitation"_s, reader.amount(now.precipitation, u"precipitation"_s)},
        {u"precipitation_probability"_s, percent(today.precipitationChance)},
        {u"rain_chance"_s, percent(highestChance(todaysHours, &WeatherHour::rain))},
        {u"snow_chance"_s, percent(highestChance(todaysHours, &WeatherHour::snowfall))},
        {u"wind"_s, reader.amount(now.windSpeed, u"windSpeed"_s)},
        {u"wind_dir"_s, now.windDirection.value ? whole(*now.windDirection.value) + u'°' : NONE},
        {u"cloud"_s, percent(now.cloudCover)},
        {u"uv"_s, today.uvIndex.value ? decimal(*today.uvIndex.value) : NONE},
        {u"location"_s, place.name},
        {u"condition_text"_s, now.text},
        {u"is_day"_s, now.isDay ? u"Day"_s : u"Night"_s},
        {u"sunrise"_s, today.sunriseText},
        {u"sunset"_s, today.sunsetText},
    };
    return model;
}
