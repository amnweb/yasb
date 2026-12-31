#pragma once

#include "services/weather/weather_places.h"

#include <functional>
#include <span>

// The free weather API of open-meteo.com
namespace openmeteo {

// The name of a value in QML and in the API
struct Field
{
    const char16_t *name;
    const char16_t *source;
};

// All values that YASB requests
std::span<const Field> currentFields();
std::span<const Field> hourlyFields();
std::span<const Field> dailyFields();

// The response data, or an error message for the user
struct Answer
{
    QJsonObject data;
    QString error;
};
using Done = std::function<void(const Answer &)>;

// done isn't called if the owner has been destroyed. units is metric or imperial.
void fetchForecast(QObject *owner, const WeatherPlace &place, const QString &units, int days, Done done);
// name can contain a region after a comma, for example "Paris, Texas"
void search(QObject *owner, const QString &text,
            std::function<void(const QList<WeatherPlace> &, const QString &error)> done);
// Whether the text is long enough for a search
bool canSearch(const QString &text);

// Sets a different server for tests
void setServer(const QString &url);

} // namespace openmeteo
