#pragma once

#include <QString>

#include <optional>

// Calculates an expression such as 2^10, 7 // 2, sqrt(144), max(1, 2) or 15% of 200. Returns nothing if the text isn't
// an expression. Supports + - * / // % ^ ** and parentheses, pi and e, and the functions abs, round, min, max, sum,
// pow, sqrt, sin, cos, tan, log, log2, log10, ceil and floor.
std::optional<QString> calculate(const QString &expression);
