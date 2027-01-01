#pragma once

#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

// A number that is missing if Open-Meteo has no value. It is null in QML then.
struct WeatherNumber
{
    std::optional<double> value;

    operator QVariant() const { return value ? QVariant(*value) : QVariant::fromValue(nullptr); }
    bool operator==(const WeatherNumber &) const = default;
};

// The current weather. An hour has the same values and some more.
struct WeatherNow
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(QVariant temperature MEMBER temperature CONSTANT)
    Q_PROPERTY(QVariant feelsLike MEMBER feelsLike CONSTANT)
    Q_PROPERTY(QVariant humidity MEMBER humidity CONSTANT)
    Q_PROPERTY(QVariant precipitation MEMBER precipitation CONSTANT)
    Q_PROPERTY(QVariant rain MEMBER rain CONSTANT)
    Q_PROPERTY(QVariant showers MEMBER showers CONSTANT)
    Q_PROPERTY(QVariant snowfall MEMBER snowfall CONSTANT)
    Q_PROPERTY(QVariant weatherCode MEMBER weatherCode CONSTANT)
    Q_PROPERTY(QVariant cloudCover MEMBER cloudCover CONSTANT)
    Q_PROPERTY(QVariant pressure MEMBER pressure CONSTANT)
    Q_PROPERTY(QVariant windSpeed MEMBER windSpeed CONSTANT)
    Q_PROPERTY(QVariant windDirection MEMBER windDirection CONSTANT)
    Q_PROPERTY(QVariant windGusts MEMBER windGusts CONSTANT)
    Q_PROPERTY(QString time MEMBER time CONSTANT)
    Q_PROPERTY(bool isDay MEMBER isDay CONSTANT)
    Q_PROPERTY(QString condition MEMBER condition CONSTANT)
    Q_PROPERTY(QString text MEMBER text CONSTANT)
    Q_PROPERTY(QString temperatureText MEMBER temperatureText CONSTANT)
    Q_PROPERTY(QString feelsLikeText MEMBER feelsLikeText CONSTANT)

public:
    WeatherNumber temperature;
    WeatherNumber feelsLike;
    WeatherNumber humidity;
    WeatherNumber precipitation;
    WeatherNumber rain;
    WeatherNumber showers;
    WeatherNumber snowfall;
    WeatherNumber weatherCode;
    WeatherNumber cloudCover;
    WeatherNumber pressure;
    WeatherNumber windSpeed;
    WeatherNumber windDirection;
    WeatherNumber windGusts;
    // The local time, such as 2026-11-03T14:00
    QString time;
    bool isDay = true;
    // The picture, see WeatherCondition
    QString condition = u"default"_s;
    QString text;
    QString temperatureText;
    QString feelsLikeText;

    bool operator==(const WeatherNow &) const = default;
};

struct WeatherHour : public WeatherNow
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(QVariant dewPoint MEMBER dewPoint CONSTANT)
    Q_PROPERTY(QVariant precipitationChance MEMBER precipitationChance CONSTANT)
    Q_PROPERTY(QVariant visibility MEMBER visibility CONSTANT)
    Q_PROPERTY(QVariant uvIndex MEMBER uvIndex CONSTANT)
    Q_PROPERTY(QString timeText MEMBER timeText CONSTANT)
    Q_PROPERTY(bool now MEMBER isNow CONSTANT)
    Q_PROPERTY(int rainChance MEMBER rainChance CONSTANT)
    Q_PROPERTY(int snowChance MEMBER snowChance CONSTANT)

public:
    WeatherNumber dewPoint;
    WeatherNumber precipitationChance;
    WeatherNumber visibility;
    WeatherNumber uvIndex;
    QString timeText;
    bool isNow = false;
    // The chance of precipitation if the weather in this hour is rain or snow, otherwise 0
    int rainChance = 0;
    int snowChance = 0;

    bool operator==(const WeatherHour &) const = default;
};

struct WeatherDay
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(QVariant weatherCode MEMBER weatherCode CONSTANT)
    Q_PROPERTY(QVariant high MEMBER high CONSTANT)
    Q_PROPERTY(QVariant low MEMBER low CONSTANT)
    Q_PROPERTY(QVariant feelsLikeHigh MEMBER feelsLikeHigh CONSTANT)
    Q_PROPERTY(QVariant feelsLikeLow MEMBER feelsLikeLow CONSTANT)
    Q_PROPERTY(QVariant daylight MEMBER daylight CONSTANT)
    Q_PROPERTY(QVariant uvIndex MEMBER uvIndex CONSTANT)
    Q_PROPERTY(QVariant precipitation MEMBER precipitation CONSTANT)
    Q_PROPERTY(QVariant rain MEMBER rain CONSTANT)
    Q_PROPERTY(QVariant showers MEMBER showers CONSTANT)
    Q_PROPERTY(QVariant snowfall MEMBER snowfall CONSTANT)
    Q_PROPERTY(QVariant precipitationHours MEMBER precipitationHours CONSTANT)
    Q_PROPERTY(QVariant precipitationChance MEMBER precipitationChance CONSTANT)
    Q_PROPERTY(QVariant windSpeed MEMBER windSpeed CONSTANT)
    Q_PROPERTY(QVariant windGusts MEMBER windGusts CONSTANT)
    Q_PROPERTY(QVariant windDirection MEMBER windDirection CONSTANT)
    Q_PROPERTY(QString sunrise MEMBER sunrise CONSTANT)
    Q_PROPERTY(QString sunset MEMBER sunset CONSTANT)
    Q_PROPERTY(QString date MEMBER date CONSTANT)
    Q_PROPERTY(int weekday MEMBER weekday CONSTANT)
    Q_PROPERTY(QString condition MEMBER condition CONSTANT)
    Q_PROPERTY(QString text MEMBER text CONSTANT)
    Q_PROPERTY(QString highText MEMBER highText CONSTANT)
    Q_PROPERTY(QString lowText MEMBER lowText CONSTANT)
    Q_PROPERTY(QString feelsLikeHighText MEMBER feelsLikeHighText CONSTANT)
    Q_PROPERTY(QString feelsLikeLowText MEMBER feelsLikeLowText CONSTANT)
    Q_PROPERTY(QString sunriseText MEMBER sunriseText CONSTANT)
    Q_PROPERTY(QString sunsetText MEMBER sunsetText CONSTANT)

public:
    WeatherNumber weatherCode;
    WeatherNumber high;
    WeatherNumber low;
    WeatherNumber feelsLikeHigh;
    WeatherNumber feelsLikeLow;
    // In seconds
    WeatherNumber daylight;
    WeatherNumber uvIndex;
    WeatherNumber precipitation;
    WeatherNumber rain;
    WeatherNumber showers;
    WeatherNumber snowfall;
    WeatherNumber precipitationHours;
    WeatherNumber precipitationChance;
    WeatherNumber windSpeed;
    WeatherNumber windGusts;
    WeatherNumber windDirection;
    // Local times, such as 2026-11-03T07:01
    QString sunrise;
    QString sunset;
    // Such as 2026-11-03
    QString date;
    // 0 is Sunday, as in Qt.locale().dayName()
    int weekday = 0;
    QString condition;
    QString text;
    QString highText;
    QString lowText;
    QString feelsLikeHighText;
    QString feelsLikeLowText;
    QString sunriseText;
    QString sunsetText;

    bool operator==(const WeatherDay &) const = default;
};
