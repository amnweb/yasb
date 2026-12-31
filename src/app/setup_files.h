#pragma once

#include <QStringList>
#include <QVariantMap>

#include <optional>

// The files for the first start: checks if the setup is needed, and writes the config, layout and theme
namespace setupfiles {

enum class Reason { New, Upgrade };

// Why the setup is needed: either config.yaml is missing or it was made for YASB 2. Returns nothing if there is a valid
// config.
std::optional<Reason> reason();

inline constexpr char THEME_NAME[] = "yasb";

// The options the user picked in the setup window
struct Choices
{
    QString edge;
    QString style;
    int thickness = 0;
    QString screens;
    bool backdrop = false;
    bool alwaysOnTop = false;
    bool hideOnFullscreen = false;
    QString autoHide;
    bool reserveSpace = false;
    QList<std::pair<QString, QStringList>> widgets;
    bool updateCheck = false;
    bool autostart = false;

    // Returns nothing if the values are invalid. The problems are logged.
    static std::optional<Choices> fromQml(const QVariantMap &map);
};

QString configText(const Choices &choices);
// Writes the layout and theme first and config.yaml last, so it never references a missing file. Returns the error, or
// an empty string.
QString write(const Choices &choices);

} // namespace setupfiles
