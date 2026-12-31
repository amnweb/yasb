#include "bar/themes.h"

#include "bar/revisions.h"
#include "config/widget_files.h"
#include "core/paths.h"

#include <QDir>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlEngine>

namespace {

QObject *create(QQmlEngine *engine, const QUrl &url, QString &error)
{
    QQmlComponent component(engine, url);
    std::unique_ptr<QObject> theme(component.isError() ? nullptr : component.create());
    if (theme && theme->property("colors").isValid())
        return theme.release();
    QStringList errors;
    for (const QQmlError &problem : component.errors())
        errors.append(problem.toString());
    error = errors.isEmpty()
                ? u"%1 is not a theme, its root must be Theme from 'import Yasb.Themes'"_s.arg(url.toLocalFile())
                : errors.join(u"; "_s);
    return nullptr;
}

} // namespace

QString themes::configFile(const QString &name, const QString &folder)
{
    QString path;
    if (name.endsWith(u".qml"_s, Qt::CaseInsensitive))
        path = QDir::cleanPath(QDir(paths::configDir()).absoluteFilePath(QDir::fromNativeSeparators(name)));
    else if (name.contains(u'.'))
        path = folder + u'/' + name + u'/' + widgets::fileName(name);
    else
        path = folder + u'/' + name + u".qml"_s;
    return QFileInfo(path).isFile() ? paths::onDisk(path) : path;
}

QString themes::file(const QString &theme)
{
    if (theme.isEmpty() || theme.compare(u"default"_s, Qt::CaseInsensitive) == 0)
        return {};
    return configFile(theme, paths::themesDir());
}

themes::Loaded themes::load(QQmlEngine *engine, const Revisions &revisions, const QString &theme, QObject *parent)
{
    Loaded loaded;
    if (const QString path = file(theme); QFileInfo(path).isFile()) {
        loaded.key = paths::key(path);
        loaded.theme = create(engine, revisions.url(path), loaded.error);
    } else if (!path.isEmpty()) {
        loaded.error = u"Theme '%1' not found: name a .qml file in %2, or a path to one"_s.arg(
            theme, QDir::toNativeSeparators(paths::themesDir()));
    }
    if (loaded.theme == nullptr) {
        QString error;
        loaded.theme = create(engine, QUrl::fromLocalFile(paths::qmlDir() + u"/Yasb/Themes/Theme.qml"_s), error);
        if (loaded.theme == nullptr) {
            qCritical().noquote() << "YASB's own theme could not load:" << error;
            return loaded;
        }
    }
    loaded.theme->setParent(parent);
    return loaded;
}
