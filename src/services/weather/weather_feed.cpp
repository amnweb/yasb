#include "services/weather/weather_feed.h"

#include "services/weather/weather_model.h"

#include <QDateTime>

namespace {
constexpr int RETRY = 15'000;
}

WeatherFeed::WeatherFeed(const Key &key)
    : m_key(key)
    , m_place(WeatherPlaces::instance().place(key.locationId))
{
    m_next.setSingleShot(true);
    connect(&m_next, &QTimer::timeout, this, &WeatherFeed::fetch);
    connect(&WeatherPlaces::instance(), &WeatherPlaces::changed, this, &WeatherFeed::onPlaceChanged);
    if (!m_place)
        return;
    const WeatherPlaces::Forecast saved = WeatherPlaces::instance().forecast(key.locationId);
    if (saved.units == key.units && openmeteo::daysIn(saved.data) >= key.days && openmeteo::isComplete(saved.data))
        m_forecast = saved;
    // Start the first request after the bar has loaded, and only when the saved forecast is outdated
    const qint64 due = m_forecast.fetched + key.interval - QDateTime::currentMSecsSinceEpoch();
    m_next.start(int(std::clamp<qint64>(due, 0, key.interval)));
}

void WeatherFeed::fetch()
{
    if (!m_place)
        return;
    m_next.stop();
    m_loading = true;
    openmeteo::fetchForecast(this, *m_place, m_key.units, m_key.days,
                             [this, request = ++m_request](const openmeteo::Answer &answer) {
                                 if (request == m_request)
                                     receive(answer);
                             });
    emit changed();
}

void WeatherFeed::receive(const openmeteo::Answer &answer)
{
    m_loading = false;
    m_error = answer.error;
    // Keep the last forecast until a new one has been loaded
    if (m_error.isEmpty()) {
        m_forecast = {answer.data, QDateTime::currentMSecsSinceEpoch(), m_key.units};
        WeatherPlaces::instance().setForecast(m_key.locationId, m_forecast);
    }
    m_next.start(m_error.isEmpty() ? m_key.interval : RETRY);
    emit changed();
}

void WeatherFeed::onPlaceChanged(const QString &id, bool moved)
{
    if (id != m_key.locationId)
        return;
    m_place = WeatherPlaces::instance().place(id);
    if (moved) {
        ++m_request;
        m_next.stop();
        m_forecast = {};
        m_loading = false;
        m_error.clear();
    }
    emit changed();
    if (moved)
        fetch();
}
