#pragma once

#include "services/weather/open_meteo.h"

#include <QTimer>

// The forecast for a location and unit system. It is loaded periodically and shared by all widgets.
class WeatherFeed : public QObject
{
    Q_OBJECT

public:
    struct Key
    {
        QString locationId;
        QString units;
        int days = 0;
        // In ms
        int interval = 0;

        auto operator<=>(const Key &) const = default;
    };

    explicit WeatherFeed(const Key &key);

    const std::optional<WeatherPlace> &place() const { return m_place; }
    // The last forecast. It is kept if a request fails.
    const WeatherPlaces::Forecast &forecast() const { return m_forecast; }
    bool isLoading() const { return m_loading; }
    QString error() const { return m_error; }

    void fetch();

Q_SIGNALS:
    void changed();

private:
    void onPlaceChanged(const QString &id, bool moved);
    void receive(const openmeteo::Answer &answer);

    const Key m_key;
    std::optional<WeatherPlace> m_place;
    WeatherPlaces::Forecast m_forecast;
    bool m_loading = false;
    QString m_error;
    // Results of earlier requests are ignored
    int m_request = 0;
    QTimer m_next;
};
