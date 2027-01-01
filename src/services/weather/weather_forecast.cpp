#include "services/weather/weather_forecast.h"

#include "services/common/shared.h"

namespace {
constexpr int SHORTEST_INTERVAL = 60'000;
constexpr int LONGEST_INTERVAL = 86'400'000;
// Open-Meteo has almost no data for days 15 and 16
constexpr int MAX_DAYS = 14;
constexpr int SEARCH_DELAY = 300;
} // namespace

WeatherForecast::WeatherForecast(QObject *parent)
    : QObject(parent)
{
    // Wait until QML has set all properties
    m_join.setSingleShot(true);
    m_join.setInterval(0);
    connect(&m_join, &QTimer::timeout, this, &WeatherForecast::join);
    m_join.start();
    m_searchDelay.setSingleShot(true);
    m_searchDelay.setInterval(SEARCH_DELAY);
    connect(&m_searchDelay, &QTimer::timeout, this, &WeatherForecast::sendSearch);
}

void WeatherForecast::setUnits(const QString &units)
{
    change(m_key.units, units == u"imperial" ? units : u"metric"_s);
}

void WeatherForecast::setForecastDays(int days)
{
    change(m_key.days, std::clamp(days, 1, MAX_DAYS));
}

void WeatherForecast::setUpdateInterval(int interval)
{
    change(m_key.interval, std::clamp(interval, SHORTEST_INTERVAL, LONGEST_INTERVAL));
}

void WeatherForecast::setTimeFormat(const QString &format)
{
    change(m_timeFormat, format == u"12h" ? format : u"24h"_s);
}

QDateTime WeatherForecast::updated() const
{
    return m_state.updated != 0 ? QDateTime::fromMSecsSinceEpoch(m_state.updated) : QDateTime();
}

QVariantList WeatherForecast::hours() const
{
    QVariantList days;
    for (const QList<WeatherHour> &hours : m_model.hours)
        days.append(QVariant::fromValue(hours));
    return days;
}

void WeatherForecast::join()
{
    if (m_feed == nullptr || m_joined != m_key) {
        if (m_feed != nullptr)
            m_feed->disconnect(this);
        m_joined = m_key;
        m_feed = sharedFor<WeatherFeed>(m_key);
        connect(m_feed.get(), &WeatherFeed::changed, this, &WeatherForecast::publish);
    }
    publish();
}

void WeatherForecast::publish()
{
    const std::optional<WeatherPlace> &place = m_feed->place();
    const WeatherPlaces::Forecast &forecast = m_feed->forecast();
    WeatherModel model = WeatherModel::empty(place);
    State state{place ? place->toVariant() : QVariantMap(), m_feed->isLoading(), m_feed->error(), forecast.fetched};
    if (place && !forecast.data.isEmpty()) {
        const WeatherStyle style{m_joined.units, m_joined.days, m_hideDecimal, m_timeFormat};
        if (const auto read = WeatherModel::from(forecast.data, style, *place))
            model = *read;
        else if (state.error.isEmpty())
            state.error = u"Could not read the forecast Open-Meteo sent."_s;
    }
    if (model != m_model) {
        m_model = model;
        emit forecastChanged();
    }
    if (state != m_state) {
        m_state = state;
        emit stateChanged();
    }
}

void WeatherForecast::refresh()
{
    if (m_feed != nullptr)
        m_feed->fetch();
}

void WeatherForecast::setLocation(const QVariantMap &place)
{
    if (const auto found = WeatherPlace::from(place))
        WeatherPlaces::instance().setPlace(m_key.locationId, *found);
}

void WeatherForecast::clearLocation()
{
    WeatherPlaces::instance().clear(m_key.locationId);
}

void WeatherForecast::search(const QString &text)
{
    m_query = text;
    ++m_searchRequest;
    if (!openmeteo::canSearch(text)) {
        m_searchDelay.stop();
        setSearch({});
        return;
    }
    setSearch({m_search.results, true, {}});
    m_searchDelay.start();
}

void WeatherForecast::sendSearch()
{
    openmeteo::search(this, m_query,
                      [this, request = m_searchRequest](const QList<WeatherPlace> &places, const QString &error) {
                          if (request != m_searchRequest)
                              return;
                          Search found{{}, false, error};
                          for (const WeatherPlace &place : places)
                              found.results.append(place.toVariant());
                          setSearch(found);
                      });
}

void WeatherForecast::setSearch(const Search &search)
{
    if (search == m_search)
        return;
    m_search = search;
    emit searchChanged();
}
