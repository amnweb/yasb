#pragma once

#include <QString>
#include <QVariantMap>

#include <optional>

// Format strings and regular expressions from the user's config, for example "{win[title]}"
namespace text {

// Replaces fields such as "{win[title]}" and "{win[process][name]:>20}" with values from nested maps. Returns nothing
// if the pattern is invalid or a field doesn't exist.
std::optional<QString> format(const QString &pattern, const QVariantMap &values);

// Replaces all matches of a regular expression. The replacement can use groups as \1, \g<1> or \g<name>. Returns
// nothing if there is no match or the pattern is invalid. Invalid patterns are logged once.
std::optional<QString> replaceMatches(const QString &text, const QString &pattern, const QString &replacement);

// Capitalizes the first letter of every word and makes all other letters lowercase
QString titleCase(const QString &text);
// Capitalizes only the first letter
QString sentenceCase(const QString &text);

} // namespace text
