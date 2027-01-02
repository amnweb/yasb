#pragma once

#include <QList>
#include <QString>

#include <optional>

// Parses CSS colors and calculates related colors
namespace colors {

struct Rgb
{
    // From 0 to 255
    int red = 0;
    int green = 0;
    int blue = 0;
    int alpha = 255;

    bool operator==(const Rgb &) const = default;
};

using Named = std::pair<QString, Rgb>;

// Supports color names, hex with or without #, three numbers, and rgb(), hsl(), hsv(), hwb(), lab(), lch(), oklab() and
// oklch()
std::optional<Rgb> parse(const QString &text);
QString hex(const Rgb &color);
// Returns the color in all formats supported by parse(), as pairs of name and text
QList<std::pair<QString, QString>> formats(const Rgb &color);
// For example hsl(9, 100%, 64%)
QString hsl(const Rgb &color);

// The contrast ratio according to WCAG, from 1 to 21
double contrast(const Rgb &first, const Rgb &second);
// Sorted from light to dark
QList<Rgb> shades(const Rgb &color);
// Returns the steps between two colors
QList<Rgb> mix(const Rgb &first, const Rgb &second, int steps);
// percent is added to the lightness. Negative values make the color darker.
Rgb lighter(const Rgb &color, int percent);
// Returns matching colors with the name of their harmony
QList<Named> harmonies(const Rgb &color);
// Simulates how the color looks with each type of color blindness
QList<Named> blindness(const Rgb &color);
// The visible difference between two colors. A value below 1 can't be seen.
double difference(const Rgb &first, const Rgb &second);

} // namespace colors
