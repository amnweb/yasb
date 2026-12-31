#pragma once

#include "services/weather/weather_places.h"

#include <QVariantList>

// The format options of a widget
struct WeatherStyle
{
    // metric or imperial
    QString units;
    int days = 7;
    bool hideDecimal = false;
    // 24h or 12h
    QString timeFormat;
};

// The forecast for QML. The names are the ones from the fields in openmeteo.
struct WeatherModel
{
    // The texts for the placeholders of the label, for example {temp: "21.4°C"}. All values are "--" if there is no
    // forecast.
    QVariantMap values;
    QString condition = u"default"_s;
    QVariantMap current;
    QVariantList days;
    // A list of hours for each day
    QVariantList hours;
    QVariantList upcoming;
    QVariantMap unitLabels;

    bool operator==(const WeatherModel &) const = default;

    static WeatherModel empty(const std::optional<WeatherPlace> &place);
    // Returns nothing if the forecast contains no times
    static std::optional<WeatherModel> from(const QJsonObject &forecast, const WeatherStyle &style,
                                            const WeatherPlace &place);
};

namespace openmeteo {
// The number of days in the forecast
int daysIn(const QJsonObject &forecast);
// Whether the forecast contains all values that YASB uses. A saved forecast can be incomplete.
bool isComplete(const QJsonObject &forecast);
} // namespace openmeteo
