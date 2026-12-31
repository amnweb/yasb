#pragma once

#include <QJsonObject>
#include <QObject>
#include <QVariantMap>

#include <optional>

// A location from the search of Open-Meteo
struct WeatherPlace
{
    QString name;
    double latitude = 0;
    double longitude = 0;
    QString country;
    QString admin1;
    QString admin2;
    QString admin3;
    QString timezone;

    bool operator==(const WeatherPlace &) const = default;

    // Returns nothing if there are no coordinates
    static std::optional<WeatherPlace> from(const QVariantMap &data);
    // The data for QML, including the region, for example "Île-de-France, France"
    QVariantMap toVariant() const;
    bool isAt(const WeatherPlace &other) const { return latitude == other.latitude && longitude == other.longitude; }
};

// The location for each locationId with its last forecast. They are saved in services/weather/locations.json in the
// AppData folder of YASB.
class WeatherPlaces : public QObject
{
    Q_OBJECT

public:
    struct Forecast
    {
        QJsonObject data;
        // In milliseconds since 1970
        qint64 fetched = 0;
        QString units;
    };

    static WeatherPlaces &instance();

    std::optional<WeatherPlace> place(const QString &id) const;
    void setPlace(const QString &id, const WeatherPlace &place);
    void clear(const QString &id);

    Forecast forecast(const QString &id) const;
    void setForecast(const QString &id, const Forecast &forecast);

Q_SIGNALS:
    // moved is false if only the name has changed
    void changed(const QString &id, bool moved);
};
