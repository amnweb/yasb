#include "config/dotenv.h"

#include "core/paths.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace {

QStringList loaded;

QString unescape(const QString &text, QStringView escapes)
{
    QString plain;
    for (qsizetype index = 0; index < text.size(); ++index) {
        if (text[index] != u'\\' || index + 1 == text.size() || !escapes.contains(text[index + 1])) {
            plain += text[index];
            continue;
        }
        const QChar next = text[++index];
        plain += next == u'n' ? u'\n' : next == u't' ? u'\t' : next == u'r' ? u'\r' : next;
    }
    return plain;
}

} // namespace

QList<std::pair<QString, QString>> dotenv::parse(const QString &text, const Lookup &environment)
{
    static const QRegularExpression line(
        uR"re(^[^\S\n]*(?:export[^\S\n]+)?(?:'([^'\n]+)'|([^=\#\s]+))[^\S\n]*(?:=[^\S\n]*(?:'((?:\\'|[^'])*)'|"((?:\\"|[^"])*)"|([^\n]*)))?[^\n]*$)re"_s,
        QRegularExpression::MultilineOption);
    static const QRegularExpression comment(u"\\s+#.*$"_s);
    static const QRegularExpression variable(u"\\$\\{([^}:]*)(?::-([^}]*))?\\}"_s);

    QList<std::pair<QString, QString>> variables;
    const auto lookup = [&](const QString &name, const QString &fallback) {
        const QString set = environment(name);
        if (!set.isNull())
            return set;
        for (auto it = variables.crbegin(); it != variables.crend(); ++it) {
            if (it->first == name)
                return it->second;
        }
        return fallback;
    };
    const QString normalized = QString(text).replace(u"\r\n"_s, u"\n"_s);
    for (const QRegularExpressionMatch &match : line.globalMatch(normalized)) {
        const QString name = match.hasCaptured(1) ? match.captured(1) : match.captured(2);
        QString value;
        if (match.hasCaptured(3))
            value = unescape(match.captured(3), u"\\'");
        else if (match.hasCaptured(4))
            value = unescape(match.captured(4), u"\\\"'ntr");
        else if (match.hasCaptured(5))
            value = match.captured(5).remove(comment).trimmed();
        else
            continue;
        QString expanded;
        qsizetype end = 0;
        for (const QRegularExpressionMatch &part : variable.globalMatch(value)) {
            expanded += value.sliced(end, part.capturedStart() - end) + lookup(part.captured(1), part.captured(2));
            end = part.capturedEnd();
        }
        variables.append({name, expanded + value.sliced(end)});
    }
    return variables;
}

void dotenv::load()
{
    QFile file(paths::configDir() + u"/.env"_s);
    if (!file.exists())
        return;
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning().noquote() << "Failed to load environment variables from" << file.fileName();
        return;
    }
    const auto environment = [](const QString &name) { return qEnvironmentVariable(name.toUtf8().constData()); };
    for (const auto &[name, value] : parse(QString::fromUtf8(file.readAll()), environment)) {
        const QByteArray key = name.toUtf8();
        if (qEnvironmentVariableIsSet(key.constData()))
            continue;
        // Use the wide version, because qputenv doesn't support Unicode
        _wputenv_s(reinterpret_cast<const wchar_t *>(name.utf16()), reinterpret_cast<const wchar_t *>(value.utf16()));
        loaded.append(name);
    }
    qInfo().noquote() << "Loaded environment variables from" << QDir::toNativeSeparators(file.fileName());
}

QStringList dotenv::loadedNames()
{
    return loaded;
}
