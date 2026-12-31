#include "core/json_file.h"

#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>

namespace {

QJsonDocument readDocument(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return {};
    QString problem = u"it is empty"_s;
    if (file.open(QIODevice::ReadOnly)) {
        QJsonParseError error;
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
        if (!document.isNull())
            return document;
        if (error.error != QJsonParseError::NoError)
            problem = error.errorString();
    } else {
        problem = file.errorString();
    }
    qWarning().noquote() << u"Could not read %1:"_s.arg(path) << problem;
    return {};
}

} // namespace

QJsonObject readJson(const QString &path)
{
    const QJsonDocument document = readDocument(path);
    if (document.isArray())
        qWarning().noquote() << u"Could not read %1: it has no object"_s.arg(path);
    return document.object();
}

QJsonArray readJsonArray(const QString &path)
{
    const QJsonDocument document = readDocument(path);
    if (document.isObject())
        qWarning().noquote() << u"Could not read %1: it has no array"_s.arg(path);
    return document.array();
}

bool writeJson(const QString &path, const QJsonDocument &data)
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(data.toJson());
        if (file.commit())
            return true;
    }
    qCritical().noquote() << u"Could not write %1:"_s.arg(path) << file.errorString();
    return false;
}
