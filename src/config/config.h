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
    // none, slide or fade
    QString type = u"slide"_s;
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
    bool enabled = true;
    // Empty for the default layout or theme
    QString layout;
    QString theme;
    QStringList screens = {u"*"_s};
    // top, bottom, left or right
    QString edge = u"top"_s;
    // left, center or right. For vertical bars: top, center or bottom.
    QString align = u"center"_s;
    BarLength length;
    int thickness = 40;
    BarMargin margin;
    bool reserveSpace = false;
    bool alwaysOnTop = false;
    bool hideOnFullscreen = false;
    // never, always or maximized
    QString autoHide = u"never"_s;
    bool backdrop = false;
    BarAnimation animation;
    // The slots and their widgets, in the same order as in config.yaml
    QList<std::pair<QString, QStringList>> widgets;

    bool vertical() const { return edge == u"left"_s || edge == u"right"_s; }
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

} // namespace config
