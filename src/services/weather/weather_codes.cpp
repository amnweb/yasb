#include "services/weather/weather_codes.h"

namespace {

struct Code
{
    int code;
    // The name of the picture without Day or Night at the end
    const char16_t *kind;
    const char16_t *text;
};

constexpr Code CODES[] = {
    {0, u"sunny", u"Clear sky"},
    {1, u"cloudy", u"Mainly clear"},
    {2, u"cloudy", u"Partly cloudy"},
    {3, u"cloudy", u"Overcast"},
    {45, u"foggy", u"Fog"},
    {48, u"foggy", u"Depositing rime fog"},
    {51, u"drizzle", u"Light drizzle"},
    {53, u"drizzle", u"Moderate drizzle"},
    {55, u"drizzle", u"Dense drizzle"},
    {56, u"drizzle", u"Light freezing drizzle"},
    {57, u"drizzle", u"Dense freezing drizzle"},
    {61, u"rainy", u"Slight rain"},
    {63, u"rainy", u"Moderate rain"},
    {65, u"rainy", u"Heavy rain"},
    {66, u"rainy", u"Light freezing rain"},
    {67, u"rainy", u"Heavy freezing rain"},
    {71, u"snowy", u"Slight snow fall"},
    {73, u"snowy", u"Moderate snow fall"},
    {75, u"snowy", u"Heavy snow fall"},
    {77, u"snowy", u"Snow grains"},
    {80, u"rainy", u"Slight rain showers"},
    {81, u"rainy", u"Moderate rain showers"},
    {82, u"rainy", u"Violent rain showers"},
    {85, u"snowy", u"Slight snow showers"},
    {86, u"snowy", u"Heavy snow showers"},
    {95, u"thunderstorm", u"Thunderstorm"},
    {96, u"thunderstorm", u"Thunderstorm with slight hail"},
    {99, u"thunderstorm", u"Thunderstorm with heavy hail"},
};

} // namespace

WeatherCondition weatherCondition(std::optional<int> code, bool isDay)
{
    const auto found = std::ranges::find(CODES, code.value_or(-1), &Code::code);
    if (found == std::end(CODES))
        return {u"default"_s, u"Unknown"_s};
    const QString text(found->text);
    if (found->code == 0 && !isDay)
        return {u"clearNight"_s, text};
    return {QString(found->kind) + (isDay ? u"Day"_s : u"Night"_s), text};
}

bool isRainCode(int code)
{
    return (code >= 51 && code <= 67) || (code >= 80 && code <= 82);
}

bool isSnowCode(int code)
{
    return (code >= 71 && code <= 77) || code == 85 || code == 86;
}
