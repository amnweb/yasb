#include "config/widget_files.h"

#include "config/config.h"
#include "core/paths.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace {

const QString MANIFEST = u"manifest.json"_s;

QString builtinFile(const QString &name)
{
    // The config can have the name in upper or lower case, but inside the program it must match exactly
    const QString id = widgets::builtinManifest(name)[u"id"_s].toString();
    return id.isEmpty() ? QString() : paths::qmlDir() + u"/Yasb/Widgets/%1/%1.qml"_s.arg(id);
}

QStringList inBars(const YasbConfig &config)
{
    QStringList names;
    for (const auto &[barName, bar] : config.bars) {
        if (!bar.enabled)
            continue;
        for (const auto &[slot, slotNames] : bar.widgets)
            names += slotNames;
    }
    names.sort();
    names.removeDuplicates();
    return names;
}

} // namespace

QString widgets::fileName(const QString &name)
{
    return name.sliced(name.lastIndexOf(u'.') + 1) + u".qml"_s;
}

QString widgets::userFile(const QString &name)
{
    return paths::widgetsDir() + u'/' + name + u'/' + fileName(name);
}

QVariantMap widgets::builtinManifests()
{
    static const QVariantMap manifests = [] {
        QVariantMap byId;
        QFile file(u":/widgets/widgets.json"_s);
        if (!file.open(QIODevice::ReadOnly))
            return byId;
        for (const QJsonValue &widget : QJsonDocument::fromJson(file.readAll())[u"widgets"_s].toArray())
            byId.insert(widget[u"id"_s].toString(), widget.toVariant());
        return byId;
    }();
    return manifests;
}

QVariantMap widgets::builtinManifest(const QString &name)
{
    const QVariantMap all = builtinManifests();
    for (auto it = all.cbegin(); it != all.cend(); ++it) {
        if (it.key().compare(name, Qt::CaseInsensitive) == 0)
            return it.value().toMap();
    }
    return {};
}

QString widgets::manifestProblem(const QString &name)
{
    std::optional<QJsonObject> manifest;
    try {
        manifest = folderManifest(paths::widgetsDir() + u'/' + name);
    } catch (const QString &problem) {
        return problem;
    }
    if (!manifest)
        return {};
    if (!manifest->contains(u"id"_s))
        return MANIFEST + u" has no id"_s;
    const QString id = manifest->value(u"id"_s).toVariant().toString();
    if (id.compare(name, Qt::CaseInsensitive) != 0)
        return u"%1 has the id %2, but its folder is %3"_s.arg(MANIFEST, id, name);
    const QVariantMap builtin = builtinManifest(name);
    const QString version = manifest->value(u"version"_s).toVariant().toString();
    if (!builtin.isEmpty() && version != builtin[u"version"_s].toString())
        return u"copy of v%1, YASB's %2 is v%3"_s.arg(version, builtin[u"id"_s].toString(),
                                                      builtin[u"version"_s].toString());
    return {};
}

std::optional<QJsonObject> widgets::folderManifest(const QString &folder)
{
    QFile file(folder + u'/' + MANIFEST);
    if (!file.exists())
        return std::nullopt;
    if (!file.open(QIODevice::ReadOnly))
        throw u"%1 can't be read: %2"_s.arg(MANIFEST, file.errorString());
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError)
        throw u"%1 can't be read: %2"_s.arg(MANIFEST, error.errorString());
    if (!document.isObject())
        throw MANIFEST + u" is not a JSON object"_s;
    return document.object();
}

QString widgets::find(const QString &name)
{
    if (const QString file = userFile(name); QFileInfo(file).isFile() && manifestProblem(name).isEmpty())
        return paths::onDisk(file);
    const QString builtin = builtinFile(name);
    return QFileInfo(builtin).isFile() ? builtin : QString();
}

QMap<QString, QList<WidgetFile>> widgets::ofBar(const BarConfig &bar)
{
    QMap<QString, QList<WidgetFile>> files;
    for (const auto &[slot, names] : bar.widgets) {
        QList<WidgetFile> &found = files[slot];
        for (const QString &name : names) {
            if (const QString path = find(name); !path.isEmpty())
                found.append({name, path});
        }
    }
    return files;
}

QStringList widgets::undefined(const YasbConfig &config)
{
    QStringList details;
    for (const QString &name : inBars(config)) {
        // If the user's widget doesn't fit this version, it is reported as outdated instead
        if (find(name).isEmpty() && !QFileInfo(userFile(name)).isFile())
            details.append(u" - \"%1\": no %1/%2 in %3 and no built-in %1 widget"_s.arg(
                name, fileName(name), QDir::toNativeSeparators(paths::widgetsDir())));
    }
    return details;
}

QStringList widgets::outdated(const YasbConfig &config)
{
    QStringList details;
    for (const QString &name : inBars(config)) {
        if (!QFileInfo(userFile(name)).isFile())
            continue;
        if (const QString problem = manifestProblem(name); !problem.isEmpty())
            details.append(u" - \"%1\" in %2: %3"_s.arg(
                name, QDir::toNativeSeparators(paths::widgetsDir() + u'/' + name), problem));
    }
    return details;
}
