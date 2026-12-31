#pragma once

#include <QString>

#include <optional>

// The meaning of a WMO weather code from Open-Meteo
struct WeatherCondition
{
    // The name of the picture, for example sunnyDay, clearNight or rainyNight. It is default for unknown codes.
    QString picture;
    QString text;
};

WeatherCondition weatherCondition(std::optional<int> code, bool isDay);

// Whether the precipitation for this code is rain or snow
bool isRainCode(int code);
bool isSnowCode(int code);
