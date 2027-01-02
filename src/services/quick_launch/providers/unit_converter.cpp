#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"

#include <QRegularExpression>

namespace {

struct Unit
{
    QString name;
    // The names of the unit in a query
    QStringList words;
    // Converts to the base unit: value * factor + offset
    double factor;
    double offset = 0;
};

struct UnitKind
{
    QString name;
    QList<Unit> units;
};

const QList<UnitKind> &unitKinds()
{
    const auto unit = [](const QString &name, const QString &words, double factor, double offset = 0) {
        return Unit{name, words.split(u','), factor, offset};
    };
    static const QList<UnitKind> all{
        {u"Length"_s,
         {unit(u"Millimeters"_s, u"mm,millimeter,millimeters"_s, 0.001),
          unit(u"Centimeters"_s, u"cm,centimeter,centimeters"_s, 0.01), unit(u"Meters"_s, u"m,meter,meters"_s, 1),
          unit(u"Kilometers"_s, u"km,kilometer,kilometers"_s, 1000), unit(u"Inches"_s, u"in,inch,inches"_s, 0.0254),
          unit(u"Feet"_s, u"ft,foot,feet"_s, 0.3048), unit(u"Yards"_s, u"yd,yard,yards"_s, 0.9144),
          unit(u"Miles"_s, u"mi,mile,miles"_s, 1609.344), unit(u"Nautical miles"_s, u"nmi"_s, 1852)}},
        {u"Weight"_s,
         {unit(u"Milligrams"_s, u"mg,milligram,milligrams"_s, 0.001), unit(u"Grams"_s, u"g,gram,grams"_s, 1),
          unit(u"Kilograms"_s, u"kg,kilogram,kilograms"_s, 1000), unit(u"Metric tons"_s, u"t,ton,tons"_s, 1e6),
          unit(u"Ounces"_s, u"oz,ounce,ounces"_s, 28.349523125), unit(u"Pounds"_s, u"lb,lbs,pound,pounds"_s, 453.59237),
          unit(u"Stones"_s, u"st,stone,stones"_s, 6350.29318)}},
        {u"Volume"_s,
         {unit(u"Milliliters"_s, u"ml,milliliter,milliliters"_s, 0.001), unit(u"Liters"_s, u"l,liter,liters"_s, 1),
          unit(u"Gallons (US)"_s, u"gal,gallon,gallons"_s, 3.785411784),
          unit(u"Quarts (US)"_s, u"qt,quart,quarts"_s, 0.946352946),
          unit(u"Pints (US)"_s, u"pt,pint,pints"_s, 0.473176473), unit(u"Cups (US)"_s, u"cup,cups"_s, 0.2365882365),
          unit(u"Fluid ounces (US)"_s, u"floz,fl oz"_s, 0.0295735295625),
          unit(u"Tablespoons"_s, u"tbsp,tablespoon,tablespoons"_s, 0.01478676478125),
          unit(u"Teaspoons"_s, u"tsp,teaspoon,teaspoons"_s, 0.00492892159375)}},
        {u"Speed"_s,
         {unit(u"m/s"_s, u"m/s"_s, 1), unit(u"km/h"_s, u"km/h,kmh,kph"_s, 1 / 3.6), unit(u"mph"_s, u"mph"_s, 0.44704),
          unit(u"Knots"_s, u"kn,knot,knots"_s, 1852.0 / 3600), unit(u"ft/s"_s, u"ft/s"_s, 0.3048)}},
        {u"Data"_s,
         {unit(u"Bytes"_s, u"b,byte,bytes"_s, 1), unit(u"Kilobytes"_s, u"kb,kilobyte,kilobytes"_s, 1024),
          unit(u"Megabytes"_s, u"mb,megabyte,megabytes"_s, 1048576),
          unit(u"Gigabytes"_s, u"gb,gigabyte,gigabytes"_s, 1073741824),
          unit(u"Terabytes"_s, u"tb,terabyte,terabytes"_s, 1099511627776),
          unit(u"Petabytes"_s, u"pb,petabyte,petabytes"_s, 1125899906842624)}},
        {u"Time"_s,
         {unit(u"Milliseconds"_s, u"ms,millisecond,milliseconds"_s, 0.001),
          unit(u"Seconds"_s, u"s,sec,second,seconds"_s, 1), unit(u"Minutes"_s, u"min,minute,minutes"_s, 60),
          unit(u"Hours"_s, u"h,hr,hour,hours"_s, 3600), unit(u"Days"_s, u"d,day,days"_s, 86400),
          unit(u"Weeks"_s, u"wk,week,weeks"_s, 604800), unit(u"Years"_s, u"yr,year,years"_s, 31557600)}},
        {u"Temperature"_s,
         {unit(u"Celsius"_s, u"c,celsius"_s, 1), unit(u"Fahrenheit"_s, u"f,fahrenheit"_s, 5.0 / 9, -160.0 / 9),
          unit(u"Kelvin"_s, u"k,kelvin"_s, 1, -273.15)}},
    };
    return all;
}

const Unit *findUnit(const UnitKind &kind, const QString &word)
{
    const auto unit = std::ranges::find_if(kind.units, [&](const Unit &unit) { return unit.words.contains(word); });
    return unit != kind.units.end() ? &*unit : nullptr;
}

QString display(double value)
{
    const double size = std::abs(value);
    // For example 31.999999999999996 °F
    if (std::abs(value - std::round(value)) < 1e-9 * std::max(size, 1.0) && size < 1e12
        && (size >= 0.5 || size < 1e-12))
        return grouped(std::round(value) + 0.0, 0);
    if (size >= 1e12 || size < 1e-6)
        return QString::number(value, 'g', 6);
    return withoutZeros(grouped(value, size < 0.01 ? 6 : 4));
}

class UnitConverter : public Provider
{
public:
    using Provider::Provider;

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        // "10 kg to lb" converts to one unit, and "10 kg" to all units
        static const QRegularExpression query(
            uR"(^(-?[\d.,]+)\s*([a-z/\s]+?)(?:\s+(?:to|in|as|->)\s+([a-z/\s]+?))?$)"_s,
            QRegularExpression::CaseInsensitiveOption);
        if (text.isEmpty())
            return {hint(u"Unit Converter"_s, u"e.g. 10 kg to lb, 100 mi to km, 72 f to c, 1 gb to mb"_s)};
        const auto match = query.match(text);
        bool isNumber = false;
        const double value = match.captured(1).remove(u',').toDouble(&isNumber);
        if (!isNumber)
            return {hint(u"Invalid format"_s, u"Try: 10 kg to lb, 100 f to c, 500 mb to gb"_s)};
        const QString fromWord = match.captured(2).toLower(), toWord = match.captured(3).toLower();
        for (const UnitKind &kind : unitKinds()) {
            const Unit *from = findUnit(kind, fromWord);
            if (from == nullptr)
                continue;
            if (toWord.isEmpty())
                return convertToAll(value, *from, kind);
            const Unit *to = findUnit(kind, toWord);
            if (to == nullptr)
                return {hint(u"Cannot convert %1 to %2"_s.arg(from->name, match.captured(3)),
                             u"Both units must be in the same category (%1)"_s.arg(kind.name))};
            return {convert(value, *from, *to)};
        }
        return {hint(u"Unknown unit: "_s + match.captured(2),
                     u"Supported: length, weight, volume, speed, data, time, temperature"_s)};
    }

    Outcome open(const SearchResult &result) override
    {
        if (!result.data.contains(u"value"_s))
            return Stay;
        copy(result.data[u"value"_s].toString());
        return Close;
    }

private:
    static SearchResult hint(const QString &title, const QString &description)
    {
        return {.title = title, .description = description, .icon = quickLaunchIcon(u"unit"_s)};
    }

    static SearchResult convert(double value, const Unit &from, const Unit &to)
    {
        const QString converted = display((value * from.factor + from.offset - to.offset) / to.factor);
        SearchResult result = hint(converted + u' ' + to.name,
                                   u"%1 %2 - press Enter to copy"_s.arg(display(value), from.name));
        result.data[u"value"_s] = converted;
        return result;
    }

    static QList<SearchResult> convertToAll(double value, const Unit &from, const UnitKind &kind)
    {
        QList<SearchResult> results;
        for (const Unit &to : kind.units) {
            if (to.name != from.name && results.size() < 6)
                results.append(convert(value, from, to));
        }
        return results;
    }
};

} // namespace

Provider *makeUnitConverter(const ProviderSettings &settings)
{
    return new UnitConverter(settings);
}
