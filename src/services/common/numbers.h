#pragma once

#include <cmath>

// Rounds to one decimal place, as used for percentages
inline double rounded(double value)
{
    return std::round(value * 10) / 10;
}
