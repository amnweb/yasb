#include "core/json_file.h"
#include "services/weather/weather_codes.h"
#include "services/weather/weather_forecast.h"
#include "support/fake_http.h"
#include "support/testing.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>

namespace {

const QVariantMap BERLIN{{u"name"_s, u"Berlin"_s},     {u"latitude"_s, 52.52},          {u"longitude"_s, 13.41},
                         {u"country"_s, u"Germany"_s}, {u"admin1"_s, u"Land Berlin"_s}, {u"population"_s, 3426354}};

QJsonArray repeated(const QJsonValue &value, int count)
{
    QJsonArray values;
    for (int index = 0; index < count; ++index)
        values.append(value);
    return values;
}

// Two days in November. The current time is 14:20 on the first day, with rain at 14:00 and snow at 20:00.
QJsonObject forecast(bool imperial = false)
{
    QJsonArray times;
    for (int hour = 0; hour < 48; ++hour)
        times.append(u"2026-11-0%1T%2:00"_s.arg(3 + hour / 24).arg(hour % 24, 2, 10, u'0'));
    QJsonObject current{{u"time"_s, u"2026-11-03T14:15"_s}};
    for (const auto &field : openmeteo::currentFields())
        current[QString(field.source)] = 1.5;
    QJsonObject hourly{{u"time"_s, times}};
    for (const auto &field : openmeteo::hourlyFields())
        hourly[QString(field.source)] = repeated(0, 48);
    QJsonObject daily{{u"time"_s, QJsonArray{u"2026-11-03"_s, u"2026-11-04"_s}}};
    for (const auto &field : openmeteo::dailyFields())
        daily[QString(field.source)] = QJsonArray{1.5, 2.5};

    current[u"temperature_2m"_s] = 12.4;
    current[u"apparent_temperature"_s] = 11;
    current[u"relative_humidity_2m"_s] = 81;
    current[u"is_day"_s] = imperial ? 0 : 1;
    current[u"weather_code"_s] = imperial ? 0 : 61;
    current[u"pressure_msl"_s] = 1012.3;
    current[u"wind_speed_10m"_s] = 14.2;
    current[u"wind_direction_10m"_s] = 230;
    daily[u"weather_code"_s] = QJsonArray{61, 3};
    daily[u"temperature_2m_max"_s] = QJsonArray{13.6, 9.0};
    daily[u"temperature_2m_min"_s] = QJsonArray{7.2, QJsonValue()};
    daily[u"sunrise"_s] = QJsonArray{u"2026-11-03T07:01"_s, u"2026-11-04T07:03"_s};
    daily[u"sunset"_s] = QJsonArray{u"2026-11-03T16:40"_s, u"2026-11-04T16:38"_s};
    daily[u"precipitation_probability_max"_s] = QJsonArray{70, 10};
    const auto setHour = [&](const QString &name, int hour, const QJsonValue &value) {
        QJsonArray values = hourly[name].toArray();
        values[hour] = value;
        hourly[name] = values;
    };
    setHour(u"weather_code"_s, 14, 61);
    setHour(u"rain"_s, 14, 0.4);
    setHour(u"precipitation_probability"_s, 14, 60);
    setHour(u"is_day"_s, 14, 1);
    setHour(u"temperature_2m"_s, 14, 14);
    setHour(u"weather_code"_s, 20, 73);
    setHour(u"snowfall"_s, 20, 0.7);
    setHour(u"precipitation_probability"_s, 20, 55);
    const QJsonObject units{{u"temperature_2m"_s, imperial ? u"°F"_s : u"°C"_s},
                            {u"wind_speed_10m"_s, imperial ? u"mp/h"_s : u"km/h"_s},
                            {u"pressure_msl"_s, u"hPa"_s},
                            {u"precipitation"_s, imperial ? u"inch"_s : u"mm"_s}};
    return {{u"current"_s, current},
            {u"hourly"_s, hourly},
            {u"daily"_s, daily},
            {u"current_units"_s, units},
            {u"hourly_units"_s, units}};
}

WeatherModel model(const WeatherStyle &style = {u"metric"_s, 7, false, u"24h"_s}, bool imperial = false)
{
    return *WeatherModel::from(forecast(imperial), style, *WeatherPlace::from(BERLIN));
}

} // namespace

class TestWeather : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_home.emplace();
        m_answer = [](const testkit::HttpRequest &request) {
            return testkit::HttpResponse::json(forecast(request.query(u"temperature_unit"_s) == u"fahrenheit"));
        };
        m_server = std::make_unique<testkit::FakeHttp>([this](const auto &request) { return m_answer(request); });
        openmeteo::setServer(m_server->url());
    }

    void aCodeNamesItsPicture()
    {
        QCOMPARE(weatherCondition(0, true).picture, u"sunnyDay"_s);
        QCOMPARE(weatherCondition(0, false).picture, u"clearNight"_s);
        QCOMPARE(weatherCondition(81, false).picture, u"rainyNight"_s);
        QCOMPARE(weatherCondition(81, false).text, u"Moderate rain showers"_s);
        QCOMPARE(weatherCondition(42, true).picture, u"default"_s);
        QCOMPARE(weatherCondition({}, true).text, u"Unknown"_s);
        QVERIFY(isRainCode(55) && isRainCode(82) && !isRainCode(71) && isSnowCode(77) && isSnowCode(86)
                && !isSnowCode(80));
    }

    void aForecastFillsTheLabel()
    {
        const QVariantMap values = model().values;
        QCOMPARE(values[u"temp"_s], u"12.4°C"_s);
        QCOMPARE(values[u"feelslike"_s], u"11.0°C"_s);
        QCOMPARE(values[u"min_temp"_s], u"7.2°C"_s);
        QCOMPARE(values[u"max_temp"_s], u"13.6°C"_s);
        QCOMPARE(values[u"humidity"_s], u"81%"_s);
        QCOMPARE(values[u"pressure"_s], u"1012.3 hPa"_s);
        QCOMPARE(values[u"wind"_s], u"14.2 km/h"_s);
        QCOMPARE(values[u"wind_dir"_s], u"230°"_s);
        QCOMPARE(values[u"precipitation"_s], u"1.5 mm"_s);
        QCOMPARE(values[u"precipitation_probability"_s], u"70%"_s);
        // Only uses the hours with precipitation
        QCOMPARE(values[u"rain_chance"_s], u"60%"_s);
        QCOMPARE(values[u"snow_chance"_s], u"55%"_s);
        QCOMPARE(values[u"uv"_s], u"1.5"_s);
        QCOMPARE(values[u"location"_s], u"Berlin"_s);
        QCOMPARE(values[u"is_day"_s], u"Day"_s);
        QCOMPARE(values[u"sunrise"_s], u"07:01"_s);
        QCOMPARE(model().current.condition, u"rainyDay"_s);
    }

    void daysAndHoursHaveTextBesideEachNumber()
    {
        const WeatherModel shown = model();
        QCOMPARE(shown.days.size(), 2);
        QCOMPARE(shown.days[0].weekday, 2);
        QCOMPARE(shown.days[0].high.value, 13.6);
        QCOMPARE(shown.days[1].condition, u"cloudyDay"_s);
        // Open-Meteo returned no value
        QVERIFY(!shown.days[1].low.value);
        QCOMPARE(shown.days[1].lowText, u"--"_s);
        QCOMPARE(shown.hours.size(), 2);
        const QList<WeatherHour> today = shown.hours[0];
        QCOMPARE(today.size(), 24);
        QCOMPARE(today[14].rainChance, 60);
        QCOMPARE(today[14].snowChance, 0);
        QCOMPARE(today[20].snowChance, 55);
        QCOMPARE(today[20].condition, u"snowyNight"_s);
        QVERIFY(today[14].isNow && !today[13].isNow);
        QCOMPARE(shown.upcoming.size(), 24);
        QCOMPARE(shown.upcoming[0].time, u"2026-11-03T14:00"_s);
        QCOMPARE(shown.upcoming[23].timeText, u"13:00"_s);
    }

    // What the widgets of users do with the forecast
    void theForecastInQml_data()
    {
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("expected");
        const auto row = [](const char *name, const QString &code, const QString &expected) {
            QTest::newRow(name) << code << expected;
        };
        row("number", u"weather.current.temperature"_s, u"12.4"_s);
        row("number of the day", u"weather.days[0].high + 1"_s, u"14.6"_s);
        row("missing number", u"weather.days[1].low === null"_s, u"true"_s);
        row("missing number with a default", u"weather.days.map(day => day.low ?? 0).join()"_s, u"7.2,0"_s);
        row("finite numbers", u"weather.days.map(day => day.low).filter(Number.isFinite).length"_s, u"1"_s);
        row("name in a variable", u"['high', 'text'].map(name => weather.days[0][name]).join()"_s,
            u"13.6,Slight rain"_s);
        row("day without hours", u"(weather.hours[5] ?? []).length"_s, u"0"_s);
        row("hour of a day", u"weather.hours[1][3].time"_s, u"2026-11-04T03:00"_s);
        row("all hours", u"[].concat(...weather.hours).length"_s, u"48"_s);
        row("current hour", u"weather.hours[0].findIndex(hour => hour.now)"_s, u"14"_s);
        row("every second hour", u"weather.upcoming.filter((hour, index) => index % 2 === 0).slice(0, 8).length"_s,
            u"8"_s);
        row("copy", u"Object.assign({}, weather.days[0], {more: 1}).highText"_s, u"13.6°C"_s);
        row("names", u"Object.keys(weather.upcoming[0]).includes('dewPoint')"_s, u"true"_s);
        row("unit", u"weather.unitLabels.windSpeed"_s, u"km/h"_s);
        row("before the forecast", u"empty.current.temperature ?? '--'"_s, u"--"_s);
        row("day before the forecast", u"(empty.days[0]?.text ?? '') + empty.days.length"_s, u"0"_s);
    }
    void theForecastInQml()
    {
        QFETCH(const QString, code);
        WeatherForecast weather, empty;
        empty.setLocationId(u"other"_s);
        QTest::qWait(20);
        weather.setLocation(BERLIN);
        QTRY_VERIFY(weather.ready());
        QQmlEngine engine;
        engine.rootContext()->setContextProperty(u"weather"_s, &weather);
        engine.rootContext()->setContextProperty(u"empty"_s, &empty);
        QQmlExpression expression(engine.rootContext(), nullptr, u"String(%1)"_s.arg(code));
        const QString result = expression.evaluate().toString();
        QVERIFY2(!expression.hasError(), qPrintable(expression.error().toString()));
        QTEST(result, "expected");
    }

    void imperialWholeDegreesAndA12HourClock()
    {
        const WeatherModel shown = model({u"imperial"_s, 1, true, u"12h"_s}, true);
        QCOMPARE(shown.values[u"temp"_s], u"12°F"_s);
        QCOMPARE(shown.values[u"wind"_s], u"14.2 mph"_s);
        QCOMPARE(shown.values[u"precipitation"_s], u"1.5 in"_s);
        QCOMPARE(shown.values[u"sunrise"_s], u"7:01 AM"_s);
        QCOMPARE(shown.values[u"sunset"_s], u"4:40 PM"_s);
        QCOMPARE(shown.current.condition, u"clearNight"_s);
        QCOMPARE(shown.days.size(), 1);
    }

    void withoutAPlaceNothingIsFetched()
    {
        WeatherForecast weather;
        QTest::qWait(50);
        QVERIFY(!weather.hasLocation() && !weather.ready() && !weather.updated().isValid());
        QCOMPARE(weather.values()[u"temp"_s], u"--"_s);
        QVERIFY(m_server->requests.isEmpty());
    }

    void aPlaceIsFetchedOnceForEveryWidgetWithItsId()
    {
        WeatherForecast first;
        WeatherForecast second;
        WeatherForecast elsewhere;
        elsewhere.setLocationId(u"other"_s);
        QTest::qWait(20);
        first.setLocation(BERLIN);
        QTRY_VERIFY(first.ready() && second.ready());
        QCOMPARE(second.location()[u"region"_s], u"Land Berlin, Germany"_s);
        QVERIFY(!elsewhere.hasLocation());
        QCOMPARE(m_server->requests.size(), 1);
        QCOMPARE(m_server->requests[0].path(), u"/v1/forecast"_s);
        QCOMPARE(m_server->requests[0].query(u"latitude"_s), u"52.52"_s);
        QCOMPARE(m_server->requests[0].query(u"forecast_days"_s), u"7"_s);
        const QJsonObject saved = readJson(paths::appData(u"services/weather/locations.json"_s))[u"weather"_s]
                                      .toObject();
        QCOMPARE(saved[u"name"_s], u"Berlin"_s);
        QVERIFY(saved.contains(u"cached_data"_s) && !saved.contains(u"population"_s));
        QCOMPARE(saved[u"units"_s], u"metric"_s);

        // If only the name of the location changes, the forecast is kept
        QVariantMap renamed = BERLIN;
        renamed[u"name"_s] = u"Home"_s;
        second.setLocation(renamed);
        QCOMPARE(first.values()[u"location"_s], u"Home"_s);
        QVERIFY(first.ready());
        QCOMPARE(m_server->requests.size(), 1);

        first.clearLocation();
        QVERIFY(!second.hasLocation() && !second.ready());
    }

    void aSavedForecastIsShownUntilItIsDue()
    {
        const auto save = [](const QJsonObject &data, qint64 age) {
            WeatherPlaces::instance().setPlace(u"weather"_s, *WeatherPlace::from(BERLIN));
            WeatherPlaces::instance().setForecast(u"weather"_s,
                                                  {data, QDateTime::currentMSecsSinceEpoch() - age, u"metric"_s});
        };
        save(forecast(), 1000);
        {
            WeatherForecast weather;
            weather.setForecastDays(2);
            QTRY_VERIFY(weather.ready());
            QTest::qWait(50);
            QVERIFY(m_server->requests.isEmpty());
            weather.setUnits(u"imperial"_s);
            QTRY_COMPARE(m_server->requests.size(), 1);
            QCOMPARE(m_server->requests[0].query(u"wind_speed_unit"_s), u"mph"_s);
        }
        save(forecast(), 4'000'000);
        {
            WeatherForecast weather;
            weather.setForecastDays(2);
            QTRY_COMPARE(m_server->requests.size(), 2);
            // Wait until the response was saved, because the next step replaces it
            QTRY_VERIFY(!weather.loading());
        }
        // A saved forecast with missing values
        QJsonObject partial = forecast();
        QJsonObject daily = partial[u"daily"_s].toObject();
        daily.remove(u"uv_index_max"_s);
        partial[u"daily"_s] = daily;
        save(partial, 1000);
        WeatherForecast weather;
        weather.setForecastDays(2);
        QTRY_COMPARE(m_server->requests.size(), 3);
    }

    void aFailureKeepsTheLastForecast_data()
    {
        QTest::addColumn<int>("status");
        QTest::addColumn<QByteArray>("body");
        QTest::addColumn<QString>("error");
        QTest::newRow("reason") << 400 << QByteArray(R"({"reason": "Too many days"})")
                                << u"Open-Meteo: Too many days"_s;
        QTest::newRow("status") << 503 << QByteArray("busy") << u"Open-Meteo returned HTTP 503."_s;
        QTest::newRow("not JSON") << 200 << QByteArray("<html>") << u"Open-Meteo sent an answer YASB could not read."_s;
        QTest::newRow("incomplete") << 200 << QByteArray("{}") << u"Open-Meteo sent an incomplete forecast."_s;
    }
    void aFailureKeepsTheLastForecast()
    {
        QFETCH(int, status);
        QFETCH(QByteArray, body);
        QFETCH(QString, error);
        WeatherForecast weather;
        QTest::qWait(20);
        weather.setLocation(BERLIN);
        QTRY_VERIFY(weather.ready());
        const QDateTime updated = weather.updated();
        m_answer = [=](const testkit::HttpRequest &) { return testkit::HttpResponse{status, body}; };
        if (status != 200)
            testkit::expectLog(QtWarningMsg, u"^Open-Meteo request failed: HTTP"_s);
        weather.refresh();
        QVERIFY(weather.loading());
        QTRY_COMPARE(weather.error(), error);
        QVERIFY(!weather.loading() && weather.ready());
        QCOMPARE(weather.updated(), updated);
    }

    void withoutTheInternetItSaysSo()
    {
        m_server.reset();
        WeatherForecast weather;
        QTest::qWait(20);
        testkit::expectLog(QtWarningMsg, u"^Open-Meteo request failed: "_s);
        weather.setLocation(BERLIN);
        QTRY_COMPARE(weather.error(), u"Could not connect to Open-Meteo."_s);
    }

    void howItReadsChangesWithoutFetching()
    {
        WeatherForecast weather;
        QTest::qWait(20);
        weather.setLocation(BERLIN);
        QTRY_VERIFY(weather.ready());
        weather.setHideDecimal(true);
        weather.setTimeFormat(u"12h"_s);
        QTRY_COMPARE(weather.values()[u"temp"_s], u"12°C"_s);
        QCOMPARE(weather.values()[u"sunrise"_s], u"7:01 AM"_s);
        QCOMPARE(m_server->requests.size(), 1);
    }

    void settingsStayInRange()
    {
        WeatherForecast weather;
        weather.setUnits(u"kelvin"_s);
        weather.setTimeFormat(u"decimal"_s);
        weather.setForecastDays(30);
        weather.setUpdateInterval(5);
        QCOMPARE(weather.units(), u"metric"_s);
        QCOMPARE(weather.timeFormat(), u"24h"_s);
        QCOMPARE(weather.forecastDays(), 14);
        QCOMPARE(weather.updateInterval(), 60'000);
    }

    void aSearchWaitsForTypingAndNarrowsByRegion()
    {
        m_answer = [](const testkit::HttpRequest &) {
            const QJsonObject inFrance{{u"name"_s, u"Paris"_s},
                                       {u"latitude"_s, 48.85},
                                       {u"longitude"_s, 2.35},
                                       {u"admin1"_s, u"Île-de-France"_s},
                                       {u"country"_s, u"France"_s}};
            const QJsonObject inTexas{{u"name"_s, u"Paris"_s},
                                      {u"latitude"_s, 33.66},
                                      {u"longitude"_s, -95.55},
                                      {u"admin1"_s, u"Texas"_s},
                                      {u"country"_s, u"United States"_s}};
            const QJsonObject nowhere{{u"name"_s, u"Paris"_s}};
            return testkit::HttpResponse::json({{u"results"_s, QJsonArray{inFrance, inTexas, nowhere}}});
        };
        WeatherForecast weather;
        weather.search(u"P"_s);
        QVERIFY(!weather.searching());
        weather.search(u"Pari"_s);
        weather.search(u"Paris"_s);
        QVERIFY(weather.searching());
        QTRY_COMPARE(weather.searchResults().size(), 2);
        QCOMPARE(m_server->requests.size(), 1);
        QCOMPARE(m_server->requests[0].query(u"name"_s), u"Paris"_s);
        weather.search(u"Paris, ile"_s);
        QTRY_COMPARE(weather.searchResults().size(), 1);
        QCOMPARE(weather.searchResults()[0].toMap()[u"region"_s], u"Île-de-France, France"_s);
        weather.search({});
        QVERIFY(weather.searchResults().isEmpty() && !weather.searching());
    }

    void theAnswerToEarlierTextIsDropped()
    {
        m_answer = [](const testkit::HttpRequest &) {
            return testkit::HttpResponse::json({{u"results"_s, QJsonArray{QJsonObject::fromVariantMap(BERLIN)}}});
        };
        WeatherForecast weather;
        weather.search(u"Berlin"_s);
        QTRY_COMPARE(m_server->requests.size(), 1);
        weather.search({});
        QTest::qWait(100);
        QVERIFY(weather.searchResults().isEmpty());
    }

private:
    std::optional<testkit::Home> m_home;
    testkit::FakeHttp::Answer m_answer;
    std::unique_ptr<testkit::FakeHttp> m_server;
};

YASB_TEST(TestWeather)
#include "tst_weather.moc"
