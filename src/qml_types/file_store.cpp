#include "qml_types/file_store.h"

#include "config/widget_files.h"
#include "core/paths.h"

#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QSaveFile>

namespace {

QString expand(const QString &path)
{
    static const QRegularExpression variable(uR"(%([^%]+)%|\$\{([^}]+)\}|\$(\w+))"_s);
    QString expanded;
    qsizetype end = 0;
    for (const QRegularExpressionMatch &match : variable.globalMatch(path)) {
        const QString name = match.captured(1) + match.captured(2) + match.captured(3);
        const QString value = qEnvironmentVariable(name.toUtf8().constData());
        expanded += path.sliced(end, match.capturedStart() - end) + (value.isNull() ? match.captured() : value);
        end = match.capturedEnd();
    }
    expanded += path.sliced(end);
    if (expanded == u"~"_s || expanded.startsWith(u"~/"_s) || expanded.startsWith(u"~\\"_s))
        expanded.replace(0, 1, QDir::homePath());
    return expanded;
}

// Returns the path with forward slashes, or an empty string if the path is empty
QString fullPath(const QString &path)
{
    const QUrl url(path);
    const QString expanded = expand((url.isLocalFile() ? url.toLocalFile() : path).trimmed());
    if (expanded.isEmpty())
        return {};
    return QDir::cleanPath(QDir(paths::configDir()).absoluteFilePath(QDir::fromNativeSeparators(expanded)));
}

// The ID of the installed config, or an empty string if it is the user's own config
QString configId()
{
    // IDs of addons have the format login.name
    static const QRegularExpression pattern(u"^[a-z0-9-]+\\.[a-z][a-z0-9]*\\z"_s);
    try {
        if (const auto manifest = widgets::folderManifest(paths::configDir())) {
            const QString id = manifest->value(u"id"_s).toString();
            return pattern.match(id).hasMatch() ? id : QString();
        }
    } catch (const QString &) {
        // The manifest is missing or invalid, so this isn't an installed config
    }
    return {};
}

} // namespace

QString FileStore::dataFolder(const QString &file)
{
    const QString real = paths::onDisk(file);
    for (const QString &root : {paths::widgetsDir(), paths::themesDir(), paths::layoutsDir()}) {
        const QString folder = paths::onDisk(root);
        if (!paths::isInside(real, folder))
            continue;
        const QStringList parts = QDir(folder).relativeFilePath(real).split(u'/');
        // The folder of the widget. Empty if the file isn't in a folder of its own.
        const QString name = parts.size() > 1 ? parts.front() : QString();
        // Addons always have their own data folder, even if they are part of an installed config
        if (name.contains(u'.'))
            return name;
        const QString id = configId();
        return id.isEmpty() || name.isEmpty() ? id + name : id + u'/' + name;
    }
    return {};
}

QString FileStore::resolve(const QString &path) const
{
    return QDir::toNativeSeparators(fullPath(path));
}

QString FileStore::dataPath(QObject *folder, const QString &name) const
{
    const QQmlContext *context = folder ? QQmlEngine::contextForObject(folder) : nullptr;
    const QUrl url = context ? context->baseUrl() : QUrl();
    const QString data = url.isLocalFile() ? dataFolder(url.toLocalFile()) : QString();
    if (data.isEmpty()) {
        qWarning().noquote() << "A DataFolder works only in a widget, theme or layout folder, not in" << url.toString();
        return {};
    }
    const QString file = QDir::fromNativeSeparators(name);
    if (name.trimmed().isEmpty() || file.startsWith(u'/') || file.contains(u':')
        || file.split(u'/').contains(u".."_s)) {
        qWarning().noquote() << u"'%1' is not a file name in the data folder %2"_s.arg(name, data);
        return {};
    }
    return QDir::toNativeSeparators(QDir::cleanPath(u"%1/data/%2/%3"_s.arg(paths::appData(), data, file)));
}

bool FileStore::exists(const QString &path) const
{
    return QFileInfo(fullPath(path)).isFile();
}

QString FileStore::read(const QString &path) const
{
    QFile file(fullPath(path));
    if (file.fileName().isEmpty() || !QFileInfo(file).isFile())
        return {};
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning().noquote() << u"Could not read %1: %2"_s.arg(file.fileName(), file.errorString());
        return {};
    }
    // Remove the byte order mark
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder.decode(file.readAll());
    if (decoder.hasError()) {
        qWarning().noquote() << u"Could not read %1: it is not UTF-8 text"_s.arg(file.fileName());
        return {};
    }
    return text;
}

bool FileStore::write(const QString &path, const QString &text) const
{
    const QString full = fullPath(path);
    if (full.isEmpty()) {
        qWarning() << "Could not write a file: no path given";
        return false;
    }
    QDir().mkpath(QFileInfo(full).path());
    QSaveFile file(full);
    const QByteArray bytes = text.toUtf8();
    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit())
        return true;
    qWarning().noquote() << u"Could not write %1: %2"_s.arg(full, file.errorString());
    return false;
}
