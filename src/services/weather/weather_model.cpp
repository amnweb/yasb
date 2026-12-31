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

// Missing values are null and not undefined
QVariantMap valuesOf(const QJsonObject &series, std::span<const Field> fields)
{
    QVariantMap values;
    for (const Field &field : fields)
        values.insert(QString(field.name), series.value(QString(field.source)).toVariant());
    return values;
}

QVariantMap valuesOf(const QJsonObject &series, std::span<const Field> fields, qsizetype index)
{
    QVariantMap values;
    for (const Field &field : fields)
        values.insert(QString(field.name), series.value(QString(field.source)).toArray().at(index).toVariant());
    return values;
}

std::optional<double> numberIn(const QVariantMap &values, const QString &name)
{
    bool ok = false;
    const double number = values.value(name).toDouble(&ok);
    return ok ? std::optional(number) : std::nullopt;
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

QString percent(std::optional<double> value)
{
    return value ? whole(*value) + u'%' : NONE;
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

    QVariantMap current() const
    {
        const QJsonObject source = m_forecast[u"current"_s].toObject();
        QVariantMap now = valuesOf(source, openmeteo::currentFields());
        now[u"time"_s] = source[u"time"_s].toString();
        describe(now);
        return now;
    }

    QVariantList hours() const
    {
        const QJsonObject source = m_forecast[u"hourly"_s].toObject();
        const QJsonArray times = source[u"time"_s].toArray();
        QVariantList hours;
        for (qsizetype index = 0; index < times.size(); ++index) {
            QVariantMap hour = valuesOf(source, openmeteo::hourlyFields(), index);
            const QString time = times[index].toString();
            hour[u"time"_s] = time;
            hour[u"timeText"_s] = clock(time);
            hour[u"now"_s] = time == m_now;
            describe(hour);
            // The chance of precipitation counts as rain or snow depending on the weather in that hour
            const QVariant chance = numberIn(hour, u"precipitationChance"_s).value_or(0);
            const int code = codeIn(hour).value_or(-1);
            hour[u"rainChance"_s] = isRainCode(code) ? chance : 0;
            hour[u"snowChance"_s] = isSnowCode(code) ? chance : 0;
            hours.append(hour);
        }
        return hours;
    }

    QVariantList days() const
    {
        const QJsonObject source = m_forecast[u"daily"_s].toObject();
        const qsizetype count = std::min<qsizetype>(openmeteo::daysIn(m_forecast), m_style.days);
        QVariantList days;
        for (qsizetype index = 0; index < count; ++index) {
            QVariantMap day = valuesOf(source, openmeteo::dailyFields(), index);
            const QString date = source[u"time"_s][index].toString();
            const WeatherCondition condition = weatherCondition(codeIn(day), true);
            day[u"date"_s] = date;
            // 0 is Sunday, as in Qt.locale().dayName()
            day[u"weekday"_s] = QDate::fromString(date, Qt::ISODate).dayOfWeek() % 7;
            day[u"condition"_s] = condition.picture;
            day[u"text"_s] = condition.text;
            day[u"highText"_s] = temperature(day, u"high"_s);
            day[u"lowText"_s] = temperature(day, u"low"_s);
            day[u"feelsLikeHighText"_s] = temperature(day, u"feelsLikeHigh"_s);
            day[u"feelsLikeLowText"_s] = temperature(day, u"feelsLikeLow"_s);
            day[u"sunriseText"_s] = clock(day[u"sunrise"_s].toString());
            day[u"sunsetText"_s] = clock(day[u"sunset"_s].toString());
            days.append(day);
        }
        return days;
    }

    // Returns the next hours, starting with the current one
    QVariantList upcoming(const QVariantList &hours) const
    {
        const auto start = std::ranges::find_if(
            hours, [&](const QVariant &hour) { return hour.toMap().value(u"time"_s).toString() >= m_now; });
        return hours.mid(start - hours.begin(), UPCOMING_HOURS);
    }

    // For example 5.4 km/h
    QString amount(const QVariantMap &values, const QString &name) const
    {
        const std::optional<double> value = numberIn(values, name);
        const QString unit = m_units.value(name).toString();
        return value ? (decimal(*value) + u' ' + unit).trimmed() : NONE;
    }

private:
    static std::optional<int> codeIn(const QVariantMap &values)
    {
        const std::optional<double> code = numberIn(values, u"weatherCode"_s);
        return code ? std::optional(int(*code)) : std::nullopt;
    }

    // Adds the values that exist for the current weather and for every hour
    void describe(QVariantMap &values) const
    {
        const bool isDay = numberIn(values, u"isDay"_s) != 0;
        const WeatherCondition condition = weatherCondition(codeIn(values), isDay);
        values[u"isDay"_s] = isDay;
        values[u"condition"_s] = condition.picture;
        values[u"text"_s] = condition.text;
        values[u"temperatureText"_s] = temperature(values, u"temperature"_s);
        values[u"feelsLikeText"_s] = temperature(values, u"feelsLike"_s);
    }

    void readUnits(const QString &part, std::span<const Field> fields)
    {
        const QJsonObject given = m_forecast[part].toObject();
        for (const Field &field : fields) {
            if (!given.contains(QString(field.source)))
                continue;
            const QString unit = given[QString(field.source)].toString();
            m_units[QString(field.name)] = unit == u"mp/h" ? u"mph"_s : unit == u"inch" ? u"in"_s : unit;
        }
    }

    QString temperature(const QVariantMap &values, const QString &name) const
    {
        const std::optional<double> value = numberIn(values, name);
        if (!value)
            return NONE;
        return (m_style.hideDecimal ? whole(*value) : decimal(*value))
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
double highestChance(const QVariantList &hours, const QString &kind)
{
    double highest = 0;
    for (const QVariant &entry : hours) {
        const QVariantMap hour = entry.toMap();
        if (numberIn(hour, kind).value_or(0) > 0)
            highest = std::max(highest, numberIn(hour, u"precipitationChance"_s).value_or(0));
    }
    return highest;
}

} // namespace

int openmeteo::daysIn(const QJsonObject &forecast)
{
    return int(forecast[u"daily"_s][u"time"_s].toArray().size());
}

bool openmeteo::isComplete(const QJsonObject &forecast)
{
    const auto hasAll = [&](const QString &part, std::span<const Field> fields) {
        const QJsonObject series = forecast[part].toObject();
        return std::ranges::all_of(fields, [&](const Field &field) { return series.contains(QString(field.source)); });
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
    const QVariantList hours = reader.hours();
    WeatherModel model;
    model.days = reader.days();
    if (hours.isEmpty() || model.days.isEmpty() || !forecast[u"current"_s][u"time"_s].isString())
        return std::nullopt;
    model.current = reader.current();
    model.condition = model.current[u"condition"_s].toString();
    model.upcoming = reader.upcoming(hours);
    model.unitLabels = reader.units();
    for (const QVariant &day : std::as_const(model.days)) {
        const QString date = day.toMap().value(u"date"_s).toString();
        QVariantList ofDay;
        std::ranges::copy_if(hours, std::back_inserter(ofDay), [&](const QVariant &hour) {
            return hour.toMap().value(u"time"_s).toString().startsWith(date);
        });
        model.hours.append(QVariant(ofDay));
    }

    const QVariantMap &now = model.current;
    const QVariantMap today = model.days.first().toMap();
    const QVariantList todaysHours = model.hours.first().toList();
    const std::optional<double> direction = numberIn(now, u"windDirection"_s);
    const std::optional<double> uv = numberIn(today, u"uvIndex"_s);
    model.values = {
        {u"temp"_s, now[u"temperatureText"_s]},
        {u"feelslike"_s, now[u"feelsLikeText"_s]},
        {u"min_temp"_s, today[u"lowText"_s]},
        {u"max_temp"_s, today[u"highText"_s]},
        {u"humidity"_s, percent(numberIn(now, u"humidity"_s))},
        {u"pressure"_s, reader.amount(now, u"pressure"_s)},
        {u"precipitation"_s, reader.amount(now, u"precipitation"_s)},
        {u"precipitation_probability"_s, percent(numberIn(today, u"precipitationChance"_s))},
        {u"rain_chance"_s, percent(highestChance(todaysHours, u"rain"_s))},
        {u"snow_chance"_s, percent(highestChance(todaysHours, u"snowfall"_s))},
        {u"wind"_s, reader.amount(now, u"windSpeed"_s)},
        {u"wind_dir"_s, direction ? whole(*direction) + u'°' : NONE},
        {u"cloud"_s, percent(numberIn(now, u"cloudCover"_s))},
        {u"uv"_s, uv ? decimal(*uv) : NONE},
        {u"location"_s, place.name},
        {u"condition_text"_s, now[u"text"_s]},
        {u"is_day"_s, now[u"isDay"_s].toBool() ? u"Day"_s : u"Night"_s},
        {u"sunrise"_s, today[u"sunriseText"_s]},
        {u"sunset"_s, today[u"sunsetText"_s]},
    };
    return model;
}
