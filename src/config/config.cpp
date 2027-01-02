#include "config/config.h"

#include "config/problems.h"
#include "core/paths.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace {

using Kind = YamlValue::Kind;

const QString INVALID_LENGTH = u"Length must be an integer, 'auto', or a percentage string (e.g. '100%')"_s;

// The values of an option and their names in config.yaml
template<typename Value>
using Names = QList<std::pair<QString, Value>>;

const Names<Qt::Edge> EDGES = {
    {u"top"_s, Qt::TopEdge},
    {u"bottom"_s, Qt::BottomEdge},
    {u"left"_s, Qt::LeftEdge},
    {u"right"_s, Qt::RightEdge},
};
const Names<BarConfig::AutoHide> AUTO_HIDE = {
    {u"never"_s, BarConfig::AutoHide::Never},
    {u"always"_s, BarConfig::AutoHide::Always},
    {u"maximized"_s, BarConfig::AutoHide::Maximized},
};
const Names<BarAnimation::Type> ANIMATIONS = {
    {u"none"_s, BarAnimation::Type::None},
    {u"slide"_s, BarAnimation::Type::Slide},
    {u"fade"_s, BarAnimation::Type::Fade},
};

// Reads a map of the config and records every problem with its path
class Reader
{
public:
    Reader(const YamlValue &map, QStringList path, Problems &problems)
        : m_map(map)
        , m_path(std::move(path))
        , m_problems(problems)
    {
        if (!map.isMap()) {
            m_problems.add(m_path, u"Input should be a valid dictionary"_s);
            return;
        }
        m_usable = true;
    }

    // Must be called after all keys have been read. Every key that is left is reported as unknown.
    void finish() const
    {
        for (const YamlValue::Entry &entry : m_map.entries) {
            if (!m_read.contains(entry.key))
                m_problems.add(at(entry.key), u"Extra inputs are not permitted"_s);
        }
    }

    const YamlValue *take(const QString &key)
    {
        m_read.append(key);
        return m_usable ? m_map.find(key) : nullptr;
    }

    QStringList at(const QString &key) const { return m_path + QStringList{key}; }

    void read(const QString &key, bool &target)
    {
        const YamlValue *value = take(key);
        if (value == nullptr)
            return;
        static const QStringList yes = {u"1"_s, u"true"_s, u"t"_s, u"yes"_s, u"y"_s, u"on"_s};
        static const QStringList no = {u"0"_s, u"false"_s, u"f"_s, u"no"_s, u"n"_s, u"off"_s};
        const QString word = value->text.toLower();
        if (value->kind == Kind::Bool)
            target = value->boolean;
        else if (value->kind == Kind::Int && (value->integer == 0 || value->integer == 1))
            target = value->integer == 1;
        else if (value->kind == Kind::Float && (value->real == 0 || value->real == 1))
            target = value->real == 1;
        else if (value->kind == Kind::String && yes.contains(word))
            target = true;
        else if (value->kind == Kind::String && no.contains(word))
            target = false;
        else
            m_problems.add(at(key), u"Input should be a valid boolean"_s);
    }

    void read(const QString &key, int &target, int minimum = std::numeric_limits<int>::min())
    {
        const YamlValue *value = take(key);
        if (value == nullptr)
            return;
        const std::optional<int> number = integer(*value, at(key));
        if (number && *number < minimum)
            m_problems.add(at(key), u"Input should be greater than or equal to %1"_s.arg(minimum));
        else if (number)
            target = *number;
    }

    template<typename Value>
    void read(const QString &key, Value &target, const Names<Value> &names)
    {
        QStringList choices;
        for (const auto &[name, value] : names)
            choices.append(name);
        if (const std::optional<QString> chosen = readChoice(key, choices))
            target = names[choices.indexOf(*chosen)].second;
    }

    std::optional<QString> readChoice(const QString &key, const QStringList &choices)
    {
        const YamlValue *value = take(key);
        if (value == nullptr)
            return std::nullopt;
        if (value->kind == Kind::String && choices.contains(value->text))
            return value->text;
        QStringList quoted;
        for (const QString &choice : choices)
            quoted.append(u"'%1'"_s.arg(choice));
        const QString last = quoted.takeLast();
        m_problems.add(at(key), u"Input should be %1 or %2"_s.arg(quoted.join(u", "_s), last));
        return std::nullopt;
    }

    // Reads an optional name
    void readName(const QString &key, QString &target)
    {
        const YamlValue *value = take(key);
        if (value == nullptr || value->kind == Kind::Null)
            return;
        if (value->kind != Kind::String)
            m_problems.add(at(key), u"Input should be a valid string"_s);
        else if (value->text.isEmpty())
            m_problems.add(at(key), u"String should have at least 1 character"_s);
        else
            target = value->text;
    }

    void read(const QString &key, BarLength &target)
    {
        const YamlValue *value = take(key);
        if (value == nullptr)
            return;
        if (value->kind == Kind::String) {
            static const QRegularExpression percent(u"^([0-9]+)%$"_s);
            if (value->text == u"auto"_s) {
                target = {BarLength::Unit::Auto, 0};
                return;
            }
            bool ok = false;
            const int number = percent.match(value->text).captured(1).toInt(&ok);
            if (ok)
                target = {BarLength::Unit::Percent, number};
            else
                m_problems.add(at(key), INVALID_LENGTH);
            return;
        }
        if (value->kind == Kind::List || value->kind == Kind::Map || value->kind == Kind::Null) {
            m_problems.add(at(key), INVALID_LENGTH);
            return;
        }
        const std::optional<int> number = integer(*value, at(key));
        if (number && *number < 0)
            m_problems.add(at(key), u"Length must be non-negative"_s);
        else if (number)
            target = {BarLength::Unit::Pixels, *number};
    }

    void read(const QString &key, QStringList &target, bool (*valid)(const QString &), const QString &problem)
    {
        if (const YamlValue *value = take(key))
            target = strings(*value, at(key), valid, problem);
    }

    QStringList strings(const YamlValue &value, const QStringList &path, bool (*valid)(const QString &),
                        const QString &problem)
    {
        if (value.kind != Kind::List) {
            m_problems.add(path, u"Input should be a valid list"_s);
            return {};
        }
        QStringList texts;
        for (qsizetype index = 0; index < value.items.size(); ++index) {
            const YamlValue &item = value.items[index];
            const QStringList place = path + QStringList{QString::number(index)};
            if (item.kind != Kind::String)
                m_problems.add(place, u"Input should be a valid string"_s);
            else if (valid != nullptr && !valid(item.text))
                m_problems.add(place, problem);
            else
                texts.append(item.text);
        }
        return texts;
    }

private:
    std::optional<int> integer(const YamlValue &value, const QStringList &path)
    {
        double number = 0;
        bool ok = true;
        switch (value.kind) {
        case Kind::Bool:
            number = value.boolean;
            break;
        case Kind::Int:
            number = double(value.integer);
            break;
        case Kind::Float:
            number = value.real;
            break;
        case Kind::String: {
            // Only digits, because YAML reads values such as 1e3 as text
            static const QRegularExpression digits(u"^[+-]?[0-9]+(?:\\.[0-9]*)?\\z"_s);
            const QString text = value.text.trimmed();
            ok = digits.match(text).hasMatch();
            number = text.toDouble();
            break;
        }
        default:
            ok = false;
        }
        if (!ok) {
            m_problems.add(path, u"Input should be a valid integer"_s);
            return std::nullopt;
        }
        if (number != std::floor(number)) {
            m_problems.add(path, u"Input should be a valid integer, got a number with a fractional part"_s);
            return std::nullopt;
        }
        if (std::abs(number) > std::numeric_limits<int>::max()) {
            m_problems.add(path, u"Input is too large"_s);
            return std::nullopt;
        }
        return int(number);
    }

    const YamlValue &m_map;
    QStringList m_path;
    Problems &m_problems;
    QStringList m_read;
    bool m_usable = false;
};

bool isSlotName(const QString &text)
{
    static const QRegularExpression pattern(u"^[A-Za-z][A-Za-z0-9_-]*\\z"_s);
    return pattern.match(text).hasMatch();
}

BarConfig readBar(const YamlValue &yaml, const QStringList &path, Problems &problems)
{
    static const YamlValue empty{.kind = Kind::Map};
    BarConfig bar;
    const qsizetype before = problems.count();
    Reader reader(yaml, path, problems);
    if (!yaml.isMap())
        return bar;
    reader.read(u"enabled"_s, bar.enabled);
    reader.readName(u"layout"_s, bar.layout);
    reader.readName(u"theme"_s, bar.theme);
    reader.read(u"screens"_s, bar.screens, nullptr, {});
    reader.read(u"edge"_s, bar.edge, EDGES);
    const std::optional<QString> align = reader.readChoice(u"align"_s,
                                                           {u"left"_s, u"center"_s, u"right"_s, u"top"_s, u"bottom"_s});
    reader.read(u"length"_s, bar.length);
    reader.read(u"thickness"_s, bar.thickness, 0);
    if (const YamlValue *value = reader.take(u"margin"_s)) {
        Reader margin(*value, reader.at(u"margin"_s), problems);
        margin.read(u"top"_s, bar.margin.top);
        margin.read(u"left"_s, bar.margin.left);
        margin.read(u"bottom"_s, bar.margin.bottom);
        margin.read(u"right"_s, bar.margin.right);
        margin.finish();
    }
    reader.read(u"reserve_space"_s, bar.reserveSpace);
    reader.read(u"always_on_top"_s, bar.alwaysOnTop);
    reader.read(u"hide_on_fullscreen"_s, bar.hideOnFullscreen);
    reader.read(u"auto_hide"_s, bar.autoHide, AUTO_HIDE);
    reader.read(u"backdrop"_s, bar.backdrop);
    if (const YamlValue *value = reader.take(u"animation"_s)) {
        Reader animation(*value, reader.at(u"animation"_s), problems);
        animation.read(u"type"_s, bar.animation.type, ANIMATIONS);
        animation.read(u"duration"_s, bar.animation.duration, 0);
        animation.finish();
    }
    if (const YamlValue *value = reader.take(u"widgets"_s)) {
        const QStringList place = reader.at(u"widgets"_s);
        if (!value->isMap())
            problems.add(place, u"Input should be a valid dictionary"_s);
        for (const YamlValue::Entry &slot : value->entries) {
            const QStringList slotPath = place + QStringList{slot.key};
            if (!slot.keyIsText || !isSlotName(slot.key))
                problems.add(slotPath,
                             u"A slot's name should start with a letter and have only letters, digits, _ and -"_s);
            bar.widgets.append({slot.key, reader.strings(slot.value, slotPath, config::isWidgetName,
                                                         u"Not a widget's name, such as Clock or amnweb.clock"_s)});
        }
    }
    reader.finish();

    // Only check this if the bar has no other problems, because the edge itself could be wrong
    if (align && problems.count() == before) {
        using Align = BarConfig::Align;
        const Names<Align> names = {
            {bar.vertical() ? u"top"_s : u"left"_s, Align::Start},
            {u"center"_s, Align::Center},
            {bar.vertical() ? u"bottom"_s : u"right"_s, Align::End},
        };
        const auto found = std::ranges::find(names, *align, &std::pair<QString, Align>::first);
        if (found != names.end())
            bar.align = found->second;
        else
            problems.add(path, u"Align must be %1, %2, %3 on a bar at the %4 edge"_s.arg(
                                   names[0].first, names[1].first, names[2].first, config::edgeName(bar.edge)));
    }
    return bar;
}

// Replaces $env:NAME in all strings with the value of the environment variable
void expandEnvironment(YamlValue &value)
{
    static const QRegularExpression pattern(u"\\$env:(\\w+)"_s, QRegularExpression::CaseInsensitiveOption
                                                                    | QRegularExpression::UseUnicodePropertiesOption);
    if (value.kind == Kind::String) {
        QString expanded;
        qsizetype end = 0;
        for (const QRegularExpressionMatch &match : pattern.globalMatch(value.text)) {
            expanded += value.text.sliced(end, match.capturedStart() - end);
            expanded += qEnvironmentVariable(match.captured(1).toUtf8().constData());
            end = match.capturedEnd();
        }
        value.text = expanded + value.text.sliced(end);
    }
    for (YamlValue &item : value.items)
        expandEnvironment(item);
    for (YamlValue::Entry &entry : value.entries)
        expandEnvironment(entry.value);
}

} // namespace

const BarConfig *YasbConfig::bar(const QString &name) const
{
    const auto found = std::ranges::find(bars, name, &std::pair<QString, BarConfig>::first);
    return found == bars.end() ? nullptr : &found->second;
}

bool config::isWidgetName(const QString &text)
{
    static const QRegularExpression pattern(u"^([A-Za-z][A-Za-z0-9_-]*\\.)?[A-Za-z][A-Za-z0-9_-]*\\z"_s);
    return pattern.match(text).hasMatch();
}

QString config::edgeName(Qt::Edge edge)
{
    return std::ranges::find(EDGES, edge, &std::pair<QString, Qt::Edge>::second)->first;
}

YasbConfig config::validate(const YamlValue &yaml)
{
    YasbConfig config;
    // An empty file or one without options is valid and uses the defaults
    if (!yaml.isMap())
        return config;
    Problems problems;
    Reader reader(yaml, {}, problems);
    reader.read(u"update_check"_s, config.updateCheck);
    reader.readName(u"theme"_s, config.theme);
    if (const YamlValue *bars = reader.take(u"bars"_s)) {
        config.bars.clear();
        if (!bars->isMap())
            problems.add({u"bars"_s}, u"Input should be a valid dictionary"_s);
        for (const YamlValue::Entry &entry : bars->entries) {
            const QStringList path = {u"bars"_s, entry.key};
            if (!entry.keyIsText)
                problems.add(path, u"A bar's name should be text"_s);
            config.bars.append({entry.key, readBar(entry.value, path, problems)});
        }
    }
    reader.finish();
    if (problems.count() > 0)
        throw ConfigError{u"The config contains validation error(s)."_s, problems.toYaml()};
    for (auto &[name, bar] : config.bars) {
        if (bar.theme.isEmpty())
            bar.theme = config.theme;
    }
    return config;
}

YasbConfig config::read()
{
    const QString path = QDir::toNativeSeparators(paths::configFile());
    QFile file(paths::configFile());
    if (!file.exists())
        throw ConfigError{u"The file '%1' could not be found."_s.arg(path), {}};
    if (!file.open(QIODevice::ReadOnly))
        throw ConfigError{u"The file '%1' could not be read."_s.arg(path), file.errorString()};
    YamlValue yaml;
    try {
        yaml = YamlValue::parse(file.readAll());
    } catch (const YamlError &error) {
        throw ConfigError{u"The file '%1' is not valid YAML."_s.arg(path), error.message};
    }
    expandEnvironment(yaml);
    try {
        return validate(yaml);
    } catch (const ConfigError &error) {
        throw ConfigError{u"The file '%1' contains validation error(s)."_s.arg(path), error.details};
    }
}

YasbConfig config::load()
{
    YasbConfig config = read();
    if (config.bars.isEmpty())
        throw ConfigError{u"No bars are configured. Add a bar to config.yaml."_s, {}};
    return config;
}
