#include "services/quick_launch/colors.h"

#include <QColor>
#include <QRegularExpression>

#include <array>
#include <cmath>
#include <numbers>

namespace {

using colors::Rgb;
// The three values of a color in any format
using Values = std::array<double, 3>;
using Matrix = std::array<Values, 3>;

constexpr Values WHITE{0.95047, 1.0, 1.08883};

double toLinear(double value)
{
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

double fromLinear(double value)
{
    value = std::clamp(value, 0.0, 1.0);
    return value <= 0.0031308 ? value * 12.92 : 1.055 * std::pow(value, 1 / 2.4) - 0.055;
}

Values linear(const Rgb &color)
{
    return {toLinear(color.red / 255.0), toLinear(color.green / 255.0), toLinear(color.blue / 255.0)};
}

// All values are between 0 and 1
Rgb toRgb(const Values &values)
{
    const auto part = [](double value) { return int(std::nearbyint(std::clamp(value, 0.0, 1.0) * 255)); };
    return {part(values[0]), part(values[1]), part(values[2])};
}

Rgb fromLinear(const Values &values)
{
    return toRgb({fromLinear(values[0]), fromLinear(values[1]), fromLinear(values[2])});
}

Values multiply(const Matrix &matrix, const Values &values)
{
    Values result{};
    for (size_t row = 0; row < 3; ++row)
        result[row] = matrix[row][0] * values[0] + matrix[row][1] * values[1] + matrix[row][2] * values[2];
    return result;
}

double luminance(const Rgb &color)
{
    const Values values = linear(color);
    return 0.2126 * values[0] + 0.7152 * values[1] + 0.0722 * values[2];
}

// In degrees
double hueOf(const Rgb &color)
{
    const double red = color.red / 255.0, green = color.green / 255.0, blue = color.blue / 255.0;
    const double most = std::max({red, green, blue}), span = most - std::min({red, green, blue});
    if (span == 0)
        return 0;
    const double sixths = most == red     ? (green - blue) / span + (green < blue ? 6 : 0)
                          : most == green ? (blue - red) / span + 2
                                          : (red - green) / span + 4;
    return std::nearbyint(sixths * 60);
}

Values toHsl(const Rgb &color)
{
    const double most = std::max({color.red, color.green, color.blue}) / 255.0;
    const double least = std::min({color.red, color.green, color.blue}) / 255.0;
    const double light = (most + least) / 2, span = most - least;
    const double saturation = span == 0 ? 0 : span / (light > 0.5 ? 2 - most - least : most + least);
    return {hueOf(color), std::nearbyint(saturation * 100), std::nearbyint(light * 100)};
}

Rgb fromHsl(const Values &hsl)
{
    const double hue = hsl[0] / 360, saturation = hsl[1] / 100, light = hsl[2] / 100;
    const double high = light < 0.5 ? light * (1 + saturation) : light + saturation - light * saturation;
    const double low = 2 * light - high;
    const auto part = [&](double turn) {
        turn -= std::floor(turn);
        if (turn < 1.0 / 6)
            return low + (high - low) * 6 * turn;
        if (turn < 0.5)
            return high;
        return turn < 2.0 / 3 ? low + (high - low) * (2.0 / 3 - turn) * 6 : low;
    };
    return toRgb({part(hue + 1.0 / 3), part(hue), part(hue - 1.0 / 3)});
}

Values toHsv(const Rgb &color)
{
    const double most = std::max({color.red, color.green, color.blue}),
                 least = std::min({color.red, color.green, color.blue});
    return {hueOf(color), std::nearbyint(most == 0 ? 0 : (most - least) / most * 100),
            std::nearbyint(most / 255 * 100)};
}

Values toHwb(const Rgb &color)
{
    const double most = std::max({color.red, color.green, color.blue}),
                 least = std::min({color.red, color.green, color.blue});
    return {hueOf(color), std::nearbyint(least / 255 * 100), std::nearbyint((1 - most / 255) * 100)};
}

Rgb fromHwb(const Values &hwb)
{
    const double white = hwb[1] / 100, black = hwb[2] / 100;
    if (white + black >= 1) {
        const double gray = white / (white + black);
        return toRgb({gray, gray, gray});
    }
    const Rgb pure = fromHsl({hwb[0], 100, 50});
    const auto part = [&](int value) { return value / 255.0 * (1 - white - black) + white; };
    return toRgb({part(pure.red), part(pure.green), part(pure.blue)});
}

Rgb fromHsv(const Values &hsv)
{
    const double saturation = hsv[1] / 100, value = hsv[2] / 100;
    return fromHwb({hsv[0], (1 - saturation) * value * 100, (1 - value) * 100});
}

Values toLab(const Rgb &color)
{
    static constexpr Matrix XYZ{
        {{0.4124564, 0.3575761, 0.1804375}, {0.2126729, 0.7151522, 0.0721750}, {0.0193339, 0.1191920, 0.9503041}}};
    Values xyz = multiply(XYZ, linear(color));
    for (size_t i = 0; i < 3; ++i) {
        const double share = xyz[i] / WHITE[i];
        xyz[i] = share > 0.008856 ? std::cbrt(share) : 7.787 * share + 16.0 / 116;
    }
    return {116 * xyz[1] - 16, 500 * (xyz[0] - xyz[1]), 200 * (xyz[1] - xyz[2])};
}

Rgb fromLab(const Values &lab)
{
    static constexpr Matrix RGB{
        {{3.2404542, -1.5371385, -0.4985314}, {-0.9692660, 1.8760108, 0.0415560}, {0.0556434, -0.2040259, 1.0572252}}};
    const double y = (lab[0] + 16) / 116;
    Values xyz{lab[1] / 500 + y, y, y - lab[2] / 200};
    for (size_t i = 0; i < 3; ++i) {
        const double cube = xyz[i] * xyz[i] * xyz[i];
        xyz[i] = (cube > 0.008856 ? cube : (xyz[i] - 16.0 / 116) / 7.787) * WHITE[i];
    }
    return fromLinear(multiply(RGB, xyz));
}

Values toOklab(const Rgb &color)
{
    static constexpr Matrix LMS{{{0.4122214708, 0.5363325363, 0.0514459929},
                                 {0.2119034982, 0.6806995451, 0.1073969566},
                                 {0.0883024619, 0.2817188376, 0.6299787005}}};
    static constexpr Matrix LAB{{{0.2104542553, 0.7936177850, -0.0040720468},
                                 {1.9779984951, -2.4285922050, 0.4505937099},
                                 {0.0259040371, 0.7827717662, -0.8086757660}}};
    Values lms = multiply(LMS, linear(color));
    std::ranges::transform(lms, lms.begin(), [](double value) { return std::cbrt(value); });
    return multiply(LAB, lms);
}

Rgb fromOklab(const Values &lab)
{
    static constexpr Matrix LMS{
        {{1, 0.3963377774, 0.2158037573}, {1, -0.1055613458, -0.0638541728}, {1, -0.0894841775, -1.2914855480}}};
    static constexpr Matrix RGB{{{4.0767416621, -3.3077115913, 0.2309699292},
                                 {-1.2684380046, 2.6097574011, -0.3413193965},
                                 {-0.0041960863, -0.7034186147, 1.7076147010}}};
    Values lms = multiply(LMS, lab);
    std::ranges::transform(lms, lms.begin(), [](double value) { return value * value * value; });
    return fromLinear(multiply(RGB, lms));
}

// Converts a LAB color to lightness, chroma and hue
Values toPolar(const Values &lab)
{
    const double hue = std::atan2(lab[2], lab[1]) * 180 / std::numbers::pi;
    return {lab[0], std::hypot(lab[1], lab[2]), hue < 0 ? hue + 360 : hue};
}

Values fromPolar(const Values &lch)
{
    const double angle = lch[2] * std::numbers::pi / 180;
    return {lch[0], lch[1] * std::cos(angle), lch[1] * std::sin(angle)};
}

// Rounds to a number of digits and removes trailing zeros
QString number(double value, int digits)
{
    const double factor = std::pow(10, digits), rounded = std::nearbyint(value * factor) / factor;
    // Avoids -0
    return QString::number(rounded == 0 ? 0 : rounded, 'g', 12);
}

Values roundedTo(Values values, int digits)
{
    const double factor = std::pow(10, digits);
    std::ranges::transform(values, values.begin(),
                           [&](double value) { return std::nearbyint(value * factor) / factor; });
    return values;
}

struct Format
{
    QString id;
    QString name;
    Values (*to)(const Rgb &);
    Rgb (*from)(const Values &);
    // The maximum of the first value
    double largest;
    // The maximum of the second and third value, or 0 if there is none
    double limit;
    int digits;
    // Whether the second and third value have a % in CSS
    bool percent;
};

const QList<Format> &allFormats()
{
    static const QList<Format> all{
        {u"hsl"_s, u"HSL"_s, toHsl, fromHsl, 360, 100, 0, true},
        {u"hsv"_s, u"HSV"_s, toHsv, fromHsv, 360, 100, 0, true},
        {u"hwb"_s, u"HWB"_s, toHwb, fromHwb, 360, 100, 0, true},
        {u"lab"_s, u"CIE LAB"_s, toLab, fromLab, 100, 0, 2, false},
        {u"lch"_s, u"CIE LCH"_s, [](const Rgb &color) { return toPolar(roundedTo(toLab(color), 2)); },
         [](const Values &values) { return fromLab(fromPolar(values)); }, 100, 0, 2, false},
        {u"oklab"_s, u"OKLAB"_s, toOklab, fromOklab, 1, 0, 4, false},
        {u"oklch"_s, u"OKLCH"_s, [](const Rgb &color) { return toPolar(roundedTo(toOklab(color), 4)); },
         [](const Values &values) { return fromOklab(fromPolar(values)); }, 1, 0, 4, false},
    };
    return all;
}

QString textOf(const Format &format, const Rgb &color)
{
    const Values values = format.to(color);
    const QString percent = format.percent ? u"%"_s : QString();
    // The last value of oklch is the hue in degrees
    const int lastDigits = format.id == u"oklch" ? 2 : format.digits;
    QStringList parts{number(values[0], format.digits), number(values[1], format.digits) + percent,
                      number(values[2], lastDigits) + percent};
    if (color.alpha == 255)
        return u"%1(%2)"_s.arg(format.id, parts.join(u", "_s));
    const QString alpha = number(color.alpha / 255.0, 2);
    // The older functions have a separate name with an a for this
    if (format.id == u"hsl" || format.id == u"hsv")
        return u"%1a(%2, %3)"_s.arg(format.id, parts.join(u", "_s), alpha);
    return u"%1(%2 / %3)"_s.arg(format.id, parts.join(u' '), alpha);
}

std::optional<Rgb> parseHex(QString digits)
{
    if (digits.size() <= 4) {
        QString doubled;
        for (const QChar digit : std::as_const(digits))
            doubled.append(digit).append(digit);
        digits = doubled;
    }
    const auto part = [&](int place) { return digits.mid(place, 2).toInt(nullptr, 16); };
    return Rgb{part(0), part(2), part(4), digits.size() == 8 ? part(6) : 255};
}

} // namespace

std::optional<Rgb> colors::parse(const QString &typed)
{
    static const QRegularExpression name(u"^[a-z ]+$"_s), hex(u"^#?([0-9a-f]{3,4}|[0-9a-f]{6}|[0-9a-f]{8})$"_s);
    static const QRegularExpression numbers(
        uR"(^(?:([a-z]+)\s*\()?\s*(-?[\d.]+)\s*[,\s]\s*(-?[\d.]+)%?\s*[,\s]\s*(-?[\d.]+)%?(?:\s*[,/\s]\s*([\d.]+)(%?))?\s*(\)?)$)"_s);
    const QString text = typed.trimmed().toLower();
    if (text == u"mint")
        return Rgb{152, 255, 152};
    if (name.match(text).hasMatch() && text != u"transparent") {
        if (const QColor color = QColor::fromString(text); color.isValid())
            return Rgb{color.red(), color.green(), color.blue()};
    }
    if (const auto match = hex.match(text); match.hasMatch())
        return parseHex(match.captured(1));
    const auto match = numbers.match(text);
    if (!match.hasMatch() || match.captured(1).isEmpty() != match.captured(7).isEmpty())
        return std::nullopt;
    const Values values{match.captured(2).toDouble(), match.captured(3).toDouble(), match.captured(4).toDouble()};
    double alpha = 1;
    if (match.hasCaptured(5) && !match.captured(5).isEmpty()) {
        // For example 0.5, 50% or 128
        alpha = match.captured(5).toDouble();
        alpha = !match.captured(6).isEmpty() ? alpha / 100 : alpha > 1 ? alpha / 255 : alpha;
        if (alpha > 1)
            return std::nullopt;
    }
    QString id = match.captured(1);
    std::optional<Rgb> color;
    if (id.isEmpty() || id == u"rgb" || id == u"rgba") {
        if (std::ranges::all_of(values, [](double value) { return value >= 0 && value <= 255; }))
            color = Rgb{int(values[0]), int(values[1]), int(values[2])};
    } else {
        if (id == u"hsla" || id == u"hsva")
            id.chop(1);
        const auto format = std::ranges::find(allFormats(), id, &Format::id);
        const auto fits = [&](double value) { return format->limit == 0 || (value >= 0 && value <= format->limit); };
        if (format != allFormats().end() && values[0] >= 0 && values[0] <= format->largest && fits(values[1])
            && fits(values[2]))
            color = format->from(values);
    }
    if (color)
        color->alpha = int(std::nearbyint(alpha * 255));
    return color;
}

QString colors::hex(const Rgb &color)
{
    const auto part = [](int value) { return u"%1"_s.arg(value, 2, 16, u'0').toUpper(); };
    return u'#' + part(color.red) + part(color.green) + part(color.blue)
           + (color.alpha < 255 ? part(color.alpha) : QString());
}

QList<std::pair<QString, QString>> colors::formats(const Rgb &color)
{
    const QString rgb = u"%1, %2, %3"_s.arg(color.red).arg(color.green).arg(color.blue);
    const bool opaque = color.alpha == 255;
    QList<std::pair<QString, QString>> texts{
        {u"HEX"_s, hex(color)},
        opaque ? std::pair(u"RGB"_s, u"rgb(%1)"_s.arg(rgb))
               : std::pair(u"RGBA"_s, u"rgba(%1, %2)"_s.arg(rgb, number(color.alpha / 255.0, 2))),
    };
    for (const Format &format : allFormats()) {
        const QString text = textOf(format, color);
        texts.append({text.startsWith(format.id + u"a("_s) ? format.name + u'A' : format.name, text});
    }
    return texts;
}

QString colors::hsl(const Rgb &color)
{
    return textOf(allFormats().first(), color);
}

double colors::contrast(const Rgb &first, const Rgb &second)
{
    const auto [darker, lighter] = std::minmax({luminance(first), luminance(second)});
    return (lighter + 0.05) / (darker + 0.05);
}

QList<Rgb> colors::shades(const Rgb &color)
{
    const Values hsl = toHsl(color);
    QList<Rgb> shades;
    // Leave out white and black
    for (int light = 95; light >= 5; light -= 9)
        shades.append(fromHsl({hsl[0], hsl[1], double(light)}));
    return shades;
}

QList<Rgb> colors::mix(const Rgb &first, const Rgb &second, int steps)
{
    QList<Rgb> mixed;
    for (int step = 0; step < steps; ++step) {
        const double share = double(step) / (steps - 1);
        const auto part = [share](int from, int to) { return int(std::nearbyint(from + (to - from) * share)); };
        mixed.append({part(first.red, second.red), part(first.green, second.green), part(first.blue, second.blue)});
    }
    return mixed;
}

Rgb colors::lighter(const Rgb &color, int percent)
{
    Values hsl = toHsl(color);
    hsl[2] = std::clamp(hsl[2] + percent, 0.0, 100.0);
    return fromHsl(hsl);
}

QList<colors::Named> colors::harmonies(const Rgb &color)
{
    const Values hsl = toHsl(color);
    QList<Named> harmonies;
    for (const auto &[name, turns] :
         std::initializer_list<std::pair<QString, QList<int>>>{{u"Complementary"_s, {180}},
                                                               {u"Analogous"_s, {330, 30}},
                                                               {u"Triadic"_s, {120, 240}},
                                                               {u"Split-Complementary"_s, {150, 210}},
                                                               {u"Tetradic"_s, {90, 180, 270}}}) {
        for (const int turn : turns)
            harmonies.append({name, fromHsl({std::fmod(hsl[0] + turn, 360), hsl[1], hsl[2]})});
    }
    return harmonies;
}

QList<colors::Named> colors::blindness(const Rgb &color)
{
    // Matrices for complete color blindness from Machado, Oliveira and Fernandes, 2009
    static constexpr Matrix PROTANOPIA{
        {{0.152286, 1.052583, -0.204868}, {0.114503, 0.786281, 0.099216}, {-0.003882, -0.048116, 1.051998}}};
    static constexpr Matrix DEUTERANOPIA{
        {{0.367322, 0.860646, -0.227968}, {0.280085, 0.672501, 0.047413}, {-0.011820, 0.042940, 0.968881}}};
    static constexpr Matrix TRITANOPIA{
        {{1.255528, -0.076749, -0.178779}, {-0.078411, 0.930809, 0.147602}, {0.004733, 0.691367, 0.303900}}};
    const Values values = linear(color);
    const double gray = luminance(color);
    return {{u"Protanopia"_s, fromLinear(multiply(PROTANOPIA, values))},
            {u"Deuteranopia"_s, fromLinear(multiply(DEUTERANOPIA, values))},
            {u"Tritanopia"_s, fromLinear(multiply(TRITANOPIA, values))},
            {u"Achromatopsia"_s, fromLinear(Values{gray, gray, gray})}};
}

double colors::difference(const Rgb &first, const Rgb &second)
{
    const Values one = toLab(first), two = toLab(second);
    return std::hypot(one[0] - two[0], one[1] - two[1], one[2] - two[2]);
}
