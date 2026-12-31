#include "app/setup_files.h"

#include "config/config.h"
#include "config/qml_ini.h"
#include "core/paths.h"
#include "core/settings.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>

namespace {

constexpr int FLOATING_GAP = 6;
// Top-level keys that only exist in YASB 2 configs
const QStringList V2_KEYS = {u"watch_config"_s, u"watch_stylesheet"_s, u"widgets"_s};
const QStringList POSITIONS = {u"left"_s, u"center"_s, u"right"_s};

QString yamlBool(bool value)
{
    return value ? u"true"_s : u"false"_s;
}

// Adds quotes if YAML would not read the value as plain text, for example * or on
QString yamlText(const QString &text)
{
    try {
        const YamlValue value = YamlValue::parse(text.toUtf8());
        if (value.kind == YamlValue::Kind::String && value.text == text)
            return text;
    } catch (const YamlError &) {
    }
    return u'\'' + QString(text).replace(u'\'', u"''"_s) + u'\'';
}

QString templates()
{
    return paths::qmlDir() + u"/Yasb/Setup"_s;
}

// Writes a layout or theme if the user doesn't have one with this name yet
QString writeTemplate(const QByteArray &text, const QString &target)
{
    if (QFile::exists(target)) {
        qInfo().noquote() << u"Keeping %1, which is already there"_s.arg(target);
        return {};
    }
    QDir().mkpath(QFileInfo(target).path());
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit())
        return file.errorString();
    qInfo().noquote() << "Created" << target;
    return {};
}

std::optional<QByteArray> readTemplate(const QString &name)
{
    QFile file(templates() + u'/' + name);
    if (file.open(QIODevice::ReadOnly))
        return file.readAll();
    qCritical().noquote() << "Could not read" << file.fileName() << file.errorString();
    return std::nullopt;
}

} // namespace

std::optional<setupfiles::Reason> setupfiles::reason()
{
    QFile file(paths::configFile());
    if (!file.exists())
        return Reason::New;
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    try {
        const YamlValue config = YamlValue::parse(file.readAll());
        if (std::ranges::any_of(V2_KEYS, [&](const QString &key) { return config.find(key) != nullptr; }))
            return Reason::Upgrade;
    } catch (const YamlError &) {
        // Broken YAML is reported when the config is loaded, so it doesn't start the setup
    }
    return std::nullopt;
}

std::optional<setupfiles::Choices> setupfiles::Choices::fromQml(const QVariantMap &map)
{
    QStringList problems;
    const auto choice = [&](const QString &key, const QStringList &allowed) {
        const QString value = map.value(key).toString();
        if (!allowed.contains(value))
            problems.append(u"%1: '%2' is not one of %3"_s.arg(key, value, allowed.join(u", "_s)));
        return value;
    };
    const auto flag = [&](const QString &key) {
        if (map.value(key).typeId() != QMetaType::Bool)
            problems.append(key + u": should be true or false"_s);
        return map.value(key).toBool();
    };
    Choices choices;
    choices.edge = choice(u"edge"_s, {u"top"_s, u"bottom"_s});
    choices.style = choice(u"style"_s, {u"bar"_s, u"floating"_s, u"islands"_s});
    choices.thickness = map.value(u"thickness"_s).toInt();
    if (choices.thickness < 1)
        problems.append(u"thickness: should be at least 1"_s);
    choices.screens = choice(u"screens"_s, {u"*"_s, u"primary"_s});
    choices.backdrop = flag(u"backdrop"_s);
    choices.alwaysOnTop = flag(u"alwaysOnTop"_s);
    choices.hideOnFullscreen = flag(u"hideOnFullscreen"_s);
    choices.autoHide = choice(u"autoHide"_s, {u"never"_s, u"always"_s, u"maximized"_s});
    choices.reserveSpace = flag(u"reserveSpace"_s);
    choices.updateCheck = flag(u"updateCheck"_s);
    choices.autostart = flag(u"autostart"_s);
    const QVariantMap widgets = map.value(u"widgets"_s).toMap();
    for (const QString &position : POSITIONS) {
        const QStringList names = widgets.value(position).toStringList();
        for (const QString &name : names) {
            if (!config::isWidgetName(name))
                problems.append(u"widgets: '%1' is not a widget's name"_s.arg(name));
        }
        if (!names.isEmpty())
            choices.widgets.append({position, names});
    }
    if (problems.isEmpty())
        return choices;
    qCritical().noquote() << "The setup got choices it cannot use:\n" + problems.join(u'\n');
    return std::nullopt;
}

QString setupfiles::configText(const Choices &choices)
{
    QStringList lines = {
        u"# YASB's configuration. Every option is explained at "_s + settings::docsUrl(),
        QString(),
        u"update_check: "_s + yamlBool(choices.updateCheck),
        u"theme: "_s + QString::fromLatin1(THEME_NAME),
        u"bars:"_s,
        u"  yasb-bar:"_s,
        u"    layout: "_s + choices.style,
        u"    screens:"_s,
        u"      - "_s + yamlText(choices.screens),
        u"    edge: "_s + choices.edge,
        u"    thickness: %1"_s.arg(choices.thickness),
    };
    if (choices.style == u"floating"_s) {
        lines.append(u"    margin:"_s);
        for (const QString &side : {choices.edge, u"left"_s, u"right"_s})
            lines.append(u"      %1: %2"_s.arg(side).arg(FLOATING_GAP));
    }
    lines += {
        u"    always_on_top: "_s + yamlBool(choices.alwaysOnTop),
        u"    hide_on_fullscreen: "_s + yamlBool(choices.hideOnFullscreen),
        u"    auto_hide: "_s + choices.autoHide,
        u"    reserve_space: "_s + yamlBool(choices.reserveSpace),
        u"    backdrop: "_s + yamlBool(choices.backdrop),
    };
    if (choices.widgets.isEmpty())
        return lines.join(u'\n') + u"\n    widgets: {}\n"_s;
    lines.append(u"    widgets:"_s);
    for (const auto &[position, names] : choices.widgets) {
        lines.append(u"      %1:"_s.arg(position));
        for (const QString &name : names)
            lines.append(u"        - "_s + yamlText(name));
    }
    return lines.join(u'\n') + u'\n';
}

QString setupfiles::write(const Choices &choices)
{
    const QString config = configText(choices);
    try {
        config::validate(YamlValue::parse(config.toUtf8()));
    } catch (const ConfigError &error) {
        qCritical().noquote() << error.message + u'\n' + error.details;
        return u"The setup's choices do not make a valid config. The log has the details."_s;
    }

    const QString layoutName = choices.style + u".qml"_s, themeName = QString::fromLatin1(THEME_NAME) + u".qml"_s;
    const auto layout = readTemplate(u"layouts/"_s + layoutName);
    auto theme = readTemplate(u"themes/"_s + themeName);
    if (!layout || !theme)
        return u"YASB's own files could not be read. The log has the details."_s;
    // The backdrop is only visible through a transparent background. Without a backdrop, use an opaque one.
    if (!choices.backdrop)
        theme->replace("Qt.alpha(colors.background, 0.85)", "colors.background");

    QString error = writeTemplate(*layout, paths::layoutsDir() + u'/' + layoutName);
    if (error.isEmpty())
        error = writeTemplate(*theme, paths::themesDir() + u'/' + themeName);
    if (error.isEmpty()) {
        QSaveFile file(paths::configFile());
        if (!file.open(QIODevice::WriteOnly) || file.write(config.toUtf8()) < 0 || !file.commit())
            error = file.errorString();
        else
            qInfo().noquote() << "Created the config" << file.fileName();
    }
    if (error.isEmpty())
        error = writeQmlIni(paths::configDir());
    if (error.isEmpty())
        return {};
    qCritical().noquote() << "The setup could not write the config:" << error;
    return u"The config could not be saved: "_s + error;
}
