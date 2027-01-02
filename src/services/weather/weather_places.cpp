#include "services/weather/weather_places.h"

#include "core/json_file.h"

namespace {

QString file()
{
    return paths::appData(u"services/weather/locations.json"_s);
}

bool isNumber(const QVariant &value)
{
    const int type = value.typeId();
    return type == QMetaType::Int || type == QMetaType::LongLong || type == QMetaType::Double;
}

} // namespace

std::optional<WeatherPlace> WeatherPlace::from(const QVariantMap &data)
{
    const QVariant latitude = data.value(u"latitude"_s);
    const QVariant longitude = data.value(u"longitude"_s);
    if (!isNumber(latitude) || !isNumber(longitude))
        return std::nullopt;
    const auto text = [&](const QString &name) { return data.value(name).toString(); };
    return WeatherPlace{text(u"name"_s),   latitude.toDouble(), longitude.toDouble(), text(u"country"_s),
                        text(u"admin1"_s), text(u"admin2"_s),   text(u"admin3"_s),    text(u"timezone"_s)};
}

QVariantMap WeatherPlace::toVariant() const
{
    QStringList region;
    for (const QString &part : {admin3, admin2, admin1, country}) {
        if (!part.isEmpty() && part != name && !region.contains(part))
            region.append(part);
    }
    return {{u"name"_s, name},       {u"latitude"_s, latitude}, {u"longitude"_s, longitude},
            {u"country"_s, country}, {u"admin1"_s, admin1},     {u"admin2"_s, admin2},
            {u"admin3"_s, admin3},   {u"timezone"_s, timezone}, {u"region"_s, region.join(u", "_s)}};
}

WeatherPlaces &WeatherPlaces::instance()
{
    static WeatherPlaces places;
    return places;
}

std::optional<WeatherPlace> WeatherPlaces::place(const QString &id) const
{
    return WeatherPlace::from(readJson(file()).value(id).toObject().toVariantMap());
}

void WeatherPlaces::setPlace(const QString &id, const WeatherPlace &place)
{
    QJsonObject all = readJson(file());
    const QJsonObject before = all.value(id).toObject();
    const std::optional<WeatherPlace> old = WeatherPlace::from(before.toVariantMap());
    const bool moved = !old || !old->isAt(place);
    QJsonObject entry = QJsonObject::fromVariantMap(place.toVariant());
    entry.remove(u"region"_s);
    if (place.name.isEmpty())
        entry[u"name"_s] = u"Unknown"_s;
    // Keep the forecast if only the name has changed
    if (!moved) {
        for (const QString &key : {u"cached_data"_s, u"last_updated_ms"_s, u"units"_s}) {
            if (before.contains(key))
                entry[key] = before[key];
        }
    }
    all[id] = entry;
    writeJson(file(), all);
    emit changed(id, moved);
}

void WeatherPlaces::clear(const QString &id)
{
    QJsonObject all = readJson(file());
    if (!all.contains(id))
        return;
    all.remove(id);
    writeJson(file(), all);
    emit changed(id, true);
}

WeatherPlaces::Forecast WeatherPlaces::forecast(const QString &id) const
{
    const QJsonObject entry = readJson(file()).value(id).toObject();
    return {entry[u"cached_data"_s].toObject(), entry[u"last_updated_ms"_s].toInteger(), entry[u"units"_s].toString()};
}

void WeatherPlaces::setForecast(const QString &id, const Forecast &forecast)
{
    QJsonObject all = readJson(file());
    QJsonObject entry = all.value(id).toObject();
    if (entry.isEmpty())
        return;
    entry[u"cached_data"_s] = forecast.data;
    entry[u"last_updated_ms"_s] = forecast.fetched;
    entry[u"units"_s] = forecast.units;
    all[id] = entry;
    writeJson(file(), all);
}
