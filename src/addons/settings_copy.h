#pragma once

#include <QString>
#include <QStringList>

#include <optional>

// Copies of built-in widgets that only contain settings: a file in the user's folder that sets the options of the
// widget
namespace addons {

// Creates the copy for a widget with the given source: a settings block with all options of its Settings component that
// have a value. Returns nothing if the widget has no settings.
std::optional<QString> settingsCopy(const QString &widget, const QString &text);

struct RefreshedCopy
{
    QString text;
    // Options from the old copy that no longer exist in the widget
    QStringList dropped;
};
// Creates a new copy and takes over the user's values and additional lines from the old one. Returns nothing if one of
// them has no settings.
std::optional<RefreshedCopy> refreshCopy(const QString &widget, const QString &old, const QString &text);

} // namespace addons
