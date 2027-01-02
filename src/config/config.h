#pragma once

#include "config/yaml_value.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>
#include <utility>

struct BarMargin
{
    int top = 0;
    int left = 0;
    int bottom = 0;
    int right = 0;

    bool operator==(const BarMargin &) const = default;
};

struct BarAnimation
{
    enum class Type { None, Slide, Fade };

    Type type = Type::Slide;
    int duration = 200;

    bool operator==(const BarAnimation &) const = default;
};

struct BarLength
{
    enum class Unit { Auto, Percent, Pixels };

    Unit unit = Unit::Percent;
    int value = 100;

    bool operator==(const BarLength &) const = default;
};

struct BarConfig
{
    // Start is the left end of a horizontal bar and the top end of a vertical one
    enum class Align { Start, Center, End };
    enum class AutoHide { Never, Always, Maximized };

    bool enabled = true;
    // Empty for the default layout or theme
    QString layout;
    QString theme;
    QStringList screens = {u"*"_s};
    Qt::Edge edge = Qt::TopEdge;
    Align align = Align::Center;
    BarLength length;
    int thickness = 40;
    BarMargin margin;
    bool reserveSpace = false;
    bool alwaysOnTop = false;
    bool hideOnFullscreen = false;
    AutoHide autoHide = AutoHide::Never;
    bool backdrop = false;
    BarAnimation animation;
    // The slots and their widgets, in the same order as in config.yaml
    QList<std::pair<QString, QStringList>> widgets;

    bool vertical() const { return edge == Qt::LeftEdge || edge == Qt::RightEdge; }
    bool operator==(const BarConfig &) const = default;
};

struct YasbConfig
{
    bool updateCheck = true;
    QString theme;
    QList<std::pair<QString, BarConfig>> bars = {{u"yasb-bar"_s, BarConfig{}}};

    const BarConfig *bar(const QString &name) const;
    bool operator==(const YasbConfig &) const = default;
};

// Thrown if the config can't be used. message explains the problem and details contains the errors.
struct ConfigError
{
    QString message;
    QString details;
};

namespace config {

// Validates a parsed config and adds the default values. Throws ConfigError with all problems as YAML in details.
YasbConfig validate(const YamlValue &yaml);

// Reads and validates config.yaml. Throws ConfigError.
YasbConfig read();
// Like read(), but also requires at least one bar. Used when YASB starts.
YasbConfig load();

// Whether text is a valid widget name: letters, digits, _ and -, with an optional namespace and a dot in front
bool isWidgetName(const QString &text);

// The name of an edge in config.yaml
QString edgeName(Qt::Edge edge);

} // namespace config
