#pragma once

#include "services/weather/weather_feed.h"
#include "services/weather/weather_model.h"

#include <QDateTime>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// The weather forecast from Open-Meteo for a widget. Widgets with the same settings share it.
class WeatherForecast : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Widgets with the same ID use the same saved location
    Q_PROPERTY(QString locationId READ locationId WRITE setLocationId NOTIFY settingsChanged)
    // metric or imperial
    Q_PROPERTY(QString units READ units WRITE setUnits NOTIFY settingsChanged)
    Q_PROPERTY(int forecastDays READ forecastDays WRITE setForecastDays NOTIFY settingsChanged)
    // In ms
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY settingsChanged)
    Q_PROPERTY(bool hideDecimal READ hideDecimal WRITE setHideDecimal NOTIFY settingsChanged)
    // 24h or 12h
    Q_PROPERTY(QString timeFormat READ timeFormat WRITE setTimeFormat NOTIFY settingsChanged)
    Q_PROPERTY(bool hasLocation READ hasLocation NOTIFY stateChanged)
    // The saved location in the format of WeatherPlace. If it is empty, the widget should let the user choose one.
    Q_PROPERTY(QVariantMap location READ location NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    // When the current forecast was loaded. Invalid if there is none.
    Q_PROPERTY(QDateTime updated READ updated NOTIFY stateChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY forecastChanged)
    // The following properties are described in WeatherModel. Before there is a forecast, current has no values.
    Q_PROPERTY(QVariantMap values READ values NOTIFY forecastChanged)
    Q_PROPERTY(QString condition READ condition NOTIFY forecastChanged)
    Q_PROPERTY(WeatherNow current READ current NOTIFY forecastChanged)
    Q_PROPERTY(QList<WeatherDay> days READ days NOTIFY forecastChanged)
    Q_PROPERTY(QVariantList hours READ hours NOTIFY forecastChanged)
    Q_PROPERTY(QList<WeatherHour> upcoming READ upcoming NOTIFY forecastChanged)
    Q_PROPERTY(QVariantMap unitLabels READ unitLabels NOTIFY forecastChanged)
    // The results of the last search. Every entry can be passed to setLocation().
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchChanged)
    Q_PROPERTY(QString searchError READ searchError NOTIFY searchChanged)

public:
    explicit WeatherForecast(QObject *parent = nullptr);

    QString locationId() const { return m_key.locationId; }
    void setLocationId(const QString &id) { change(m_key.locationId, id); }
    QString units() const { return m_key.units; }
    void setUnits(const QString &units);
    int forecastDays() const { return m_key.days; }
    void setForecastDays(int days);
    int updateInterval() const { return m_key.interval; }
    void setUpdateInterval(int interval);
    bool hideDecimal() const { return m_hideDecimal; }
    void setHideDecimal(bool hide) { change(m_hideDecimal, hide); }
    QString timeFormat() const { return m_timeFormat; }
    void setTimeFormat(const QString &format);

    bool hasLocation() const { return !m_state.location.isEmpty(); }
    QVariantMap location() const { return m_state.location; }
    bool loading() const { return m_state.loading; }
    QString error() const { return m_state.error; }
    QDateTime updated() const;

    bool ready() const { return !m_model.days.isEmpty(); }
    QVariantMap values() const { return m_model.values; }
    QString condition() const { return m_model.current.condition; }
    const WeatherNow &current() const { return m_model.current; }
    const QList<WeatherDay> &days() const { return m_model.days; }
    // A list of WeatherHour for each day
    QVariantList hours() const;
    const QList<WeatherHour> &upcoming() const { return m_model.upcoming; }
    QVariantMap unitLabels() const { return m_model.unitLabels; }

    QVariantList searchResults() const { return m_search.results; }
    bool searching() const { return m_search.running; }
    QString searchError() const { return m_search.error; }

    Q_INVOKABLE void refresh();
    // Sets the location for all widgets with this locationId. location is one of searchResults or a map such as ({
    // name: "London", latitude: 51.51, longitude: -0.13 }). If the location hasn't changed, the forecast is kept.
    Q_INVOKABLE void setLocation(const QVariantMap &place);
    Q_INVOKABLE void clearLocation();
    // Searches for a location after the user has stopped typing. A region can be added after a comma, for example
    // "Paris, Texas".
    Q_INVOKABLE void search(const QString &text);

Q_SIGNALS:
    void settingsChanged();
    void forecastChanged();
    void stateChanged();
    void searchChanged();

private:
    struct State
    {
        QVariantMap location;
        bool loading = false;
        QString error;
        qint64 updated = 0;

        bool operator==(const State &) const = default;
    };
    struct Search
    {
        QVariantList results;
        bool running = false;
        QString error;

        bool operator==(const Search &) const = default;
    };

    template<typename Value>
    void change(Value &setting, const Value &value)
    {
        if (setting == value)
            return;
        setting = value;
        emit settingsChanged();
        m_join.start();
    }
    void join();
    void publish();
    void sendSearch();
    void setSearch(const Search &search);

    WeatherFeed::Key m_key{u"weather"_s, u"metric"_s, 7, 3'600'000};
    bool m_hideDecimal = false;
    QString m_timeFormat = u"24h"_s;

    std::shared_ptr<WeatherFeed> m_feed;
    WeatherFeed::Key m_joined;
    WeatherModel m_model = WeatherModel::empty({});
    State m_state;
    QTimer m_join;

    QString m_query;
    Search m_search;
    // Results of an earlier search are ignored
    int m_searchRequest = 0;
    QTimer m_searchDelay;
};
