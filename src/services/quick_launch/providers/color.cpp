#include "services/quick_launch/colors.h"
#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"

#include <QRandomGenerator>
#include <QRegularExpression>

namespace {

using colors::Rgb;

const QString ICON = u"color"_s;

// An image with one color or two colors next to each other
QString swatch(const Rgb &color, const std::optional<Rgb> &right = {})
{
    const auto opaque = [](Rgb color) {
        color.alpha = 255;
        return colors::hex(color);
    };
    QString svg =
        uR"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><rect width="24" height="24" rx="5" fill="%1"/>)"_s
            .arg(opaque(right.value_or(color)));
    if (right)
        svg += uR"(<path d="M5,0H12V24H5A5,5 0 0,1 0,19V5A5,5 0 0,1 5,0Z" fill="%1"/>)"_s.arg(opaque(color));
    return svgUrl(svg + u"</svg>"_s);
}

QString rgbText(const Rgb &color)
{
    return u"rgb(%1, %2, %3)"_s.arg(color.red).arg(color.green).arg(color.blue);
}

SearchResult hint(const QString &title, const QString &description)
{
    return {.title = title, .description = description, .icon = quickLaunchIcon(ICON)};
}

// A result that shows all formats of the color when it is selected
SearchResult row(const Rgb &color, const QString &description, const QString &label = {})
{
    return {.title = label + colors::hex(color),
            .description = description,
            .icon = swatch(color),
            .query = colors::hex(color)};
}

QList<SearchResult> overview()
{
    const auto command = [](const QString &title, const QString &description, const QString &text) {
        SearchResult result = hint(title, description);
        result.query = text;
        return result;
    };
    SearchResult picker = hint(u"Pick Color from Screen"_s,
                               u"Open a magnifying loupe to pick any color from the desktop"_s);
    picker.icon = quickLaunchIcon(u"color-picker"_s);
    picker.picksColor = true;
    return {
        hint(u"Color Converter"_s,
             u"Type a color: #hex, rgb(), hsl(), hsv(), hwb(), lab(), lch(), oklab(), oklch(), or name"_s),
        picker,
        command(u"Random Color"_s, u"Generate a random color with all conversions"_s, u"random"_s),
        command(u"Contrast Check"_s, u"Type: contrast #fff vs #333"_s, u"contrast "_s),
        command(u"Mix / Blend"_s, u"Type: mix #ff0000 + #0000ff"_s, u"mix "_s),
        command(u"Lighten / Darken"_s, u"Type: lighten #ff6347 20 or darken #ff6347 20"_s, u"lighten "_s),
        command(u"Color Harmonies"_s, u"Type: harmony #ff6347"_s, u"harmony "_s),
        command(u"Color Blindness Simulation"_s, u"Type: blind #ff6347"_s, u"blind "_s),
    };
}

QList<SearchResult> randomColors()
{
    QList<SearchResult> rows;
    const auto part = [] { return int(QRandomGenerator::global()->bounded(256)); };
    for (int i = 0; i < 20; ++i) {
        const Rgb color{part(), part(), part()};
        rows.append(row(color, rgbText(color) + u" - press Enter to view all conversions"_s));
    }
    return rows;
}

QList<SearchResult> contrastRows(const Rgb &first, const Rgb &second)
{
    const double ratio = colors::contrast(first, second);
    const QString text = QString::number(ratio, 'f', 2) + u":1"_s;
    const QString grade = ratio >= 7     ? u"AAA - AAA Large"_s
                          : ratio >= 4.5 ? u"AA - AAA Large"_s
                          : ratio >= 3   ? u"Fail - AA Large"_s
                                         : u"Fail"_s;
    return {{.title = text,
             .description = u"WCAG Contrast - "_s + grade,
             .icon = swatch(first, second),
             .data = {{u"value"_s, text}}},
            row(first, rgbText(first) + u" - press Enter to view conversions"_s),
            row(second, rgbText(second) + u" - press Enter to view conversions"_s)};
}

QList<SearchResult> mixRows(const Rgb &first, const Rgb &second, int steps)
{
    QList<SearchResult> rows;
    for (const Rgb &color : colors::mix(first, second, steps)) {
        const double percent = std::nearbyint(100.0 * double(rows.size()) / (steps - 1));
        rows.append(row(color, u"%1 - %2% blend - press Enter to view conversions"_s.arg(rgbText(color)).arg(percent)));
    }
    return rows;
}

QList<SearchResult> lightnessRows(const Rgb &color, int amount, bool darker)
{
    QList<SearchResult> rows{row(color, rgbText(color), u"Original: "_s)};
    for (int step = 0; step < amount;) {
        step = std::min(step + 10, amount);
        const Rgb changed = colors::lighter(color, darker ? -step : step);
        rows.append(
            row(changed, u"%1 - %2 %3%"_s.arg(rgbText(changed), darker ? u"Darken"_s : u"Lighten"_s).arg(step)));
    }
    return rows;
}

QList<SearchResult> harmonyRows(const Rgb &color)
{
    QList<SearchResult> rows{row(color, rgbText(color), u"Base: "_s)};
    for (const auto &[name, other] : colors::harmonies(color))
        rows.append(row(other, name + u" - "_s + rgbText(other)));
    return rows;
}

QList<SearchResult> blindnessRows(const Rgb &color)
{
    static const QHash<QString, QString> causes{{u"Protanopia"_s, u"No red cones"_s},
                                                {u"Deuteranopia"_s, u"No green cones"_s},
                                                {u"Tritanopia"_s, u"No blue cones"_s},
                                                {u"Achromatopsia"_s, u"Total color blindness"_s}};
    QList<SearchResult> rows{row(color, rgbText(color) + u" - Normal vision"_s, u"Original: "_s)};
    for (const auto &[name, seen] : colors::blindness(color)) {
        const double difference = colors::difference(color, seen);
        const QString shift = difference < 1    ? u"No change"_s
                              : difference < 5  ? u"Slight shift"_s
                              : difference < 15 ? u"Moderate shift"_s
                              : difference < 30 ? u"Strong shift"_s
                                                : u"Very different"_s;
        SearchResult result = row(seen, u"%1 · %2 · %3"_s.arg(causes[name], shift, rgbText(seen)), name + u": "_s);
        result.icon = swatch(color, seen);
        rows.append(result);
    }
    return rows;
}

QList<SearchResult> conversions(const Rgb &color)
{
    QList<SearchResult> rows;
    for (const auto &[name, text] : colors::formats(color)) {
        rows.append({.title = text,
                     .description = name + u" - press Enter to copy"_s,
                     .icon = swatch(color),
                     .data = {{u"value"_s, text}}});
    }
    for (const Rgb &shade : colors::shades(color))
        rows.append(row(shade, rgbText(shade) + u" - "_s + colors::hsl(shade)));
    return rows;
}

class Color : public Provider
{
public:
    using Provider::Provider;

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        if (text.isEmpty())
            return overview();
        const auto [command, rest] = splitCommand(text);
        if (command == u"random")
            return randomColors();
        if (command == u"contrast" || command == u"vs")
            return withTwoColors(rest, u"Contrast Check"_s, u"contrast #ffffff vs #333333"_s,
                                 [](const Rgb &first, const Rgb &second, int) { return contrastRows(first, second); });
        if (command == u"mix")
            return withTwoColors(rest, u"Mix / Blend"_s, u"mix #ff0000 + #0000ff"_s, mixRows);
        if (command == u"lighten" || command == u"darken")
            return withAmount(rest, command == u"darken");
        if (command == u"harmony" || command == u"harmonies")
            return withColor(rest, u"Color Harmonies"_s, u"harmony #ff6347"_s, harmonyRows);
        if (command == u"blind" || command == u"cvd" || command == u"colorblind")
            return withColor(rest, u"Color Blindness Simulation"_s, u"blind #ff6347"_s, blindnessRows);
        if (const auto color = colors::parse(text))
            return conversions(*color);
        return {hint(u"Invalid color"_s,
                     u"Try: #FF550090, rgba(255,85,0,0.5), hsl(20,100,50), lab(50,0,0), oklab(0.5,0,0)"_s)};
    }

    Outcome open(const SearchResult &result) override
    {
        if (!result.data.contains(u"value"_s))
            return Stay;
        copy(result.data[u"value"_s].toString());
        return Close;
    }

private:
    static QList<SearchResult> cannotRead(const QString &text, const QString &example)
    {
        return {hint(u"Cannot parse: "_s + text, u"Use: "_s + example)};
    }

    static QList<SearchResult> withColor(const QString &text, const QString &title, const QString &example,
                                         QList<SearchResult> (*make)(const Rgb &))
    {
        if (text.isEmpty())
            return {hint(title, u"Enter a color: "_s + example)};
        const auto color = colors::parse(text);
        return color ? make(*color) : cannotRead(text, example);
    }

    static QList<SearchResult> withTwoColors(const QString &text, const QString &title, const QString &example,
                                             QList<SearchResult> (*make)(const Rgb &, const Rgb &, int))
    {
        static const QRegularExpression two(uR"(^(.+?)\s+(?:vs\.?|and|&|\+)\s+(.+?)(?:\s+(\d+))?$)"_s,
                                            QRegularExpression::CaseInsensitiveOption);
        const auto match = two.match(text);
        if (!match.hasMatch())
            return {hint(title, u"Enter two colors: "_s + example)};
        const auto first = colors::parse(match.captured(1)), second = colors::parse(match.captured(2));
        if (!first || !second)
            return cannotRead(match.captured(first ? 2 : 1), example);
        return make(*first, *second, match.captured(3).isEmpty() ? 7 : std::clamp(match.captured(3).toInt(), 3, 20));
    }

    static QList<SearchResult> withAmount(const QString &text, bool darker)
    {
        static const QRegularExpression parts(uR"(^(.+?)\s+(\d+)%?$)"_s);
        const QString example = darker ? u"darken #ff6347 20"_s : u"lighten #ff6347 20"_s;
        const auto match = parts.match(text);
        if (!match.hasMatch())
            return {hint(darker ? u"Darken"_s : u"Lighten"_s, u"Enter a color and amount: "_s + example)};
        const auto color = colors::parse(match.captured(1));
        return color ? lightnessRows(*color, std::min(match.captured(2).toInt(), 100), darker)
                     : cannotRead(match.captured(1), example);
    }
};

} // namespace

Provider *makeColor(const ProviderSettings &settings)
{
    return new Color(settings);
}
