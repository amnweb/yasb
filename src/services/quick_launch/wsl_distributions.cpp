#include "services/quick_launch/wsl_distributions.h"

#include <QRegularExpression>
#include <QStringDecoder>

namespace {

// Returns the rows below the header. The header is the first line with more than one column.
QList<QStringList> readTable(const QString &text)
{
    static const QRegularExpression gap(u"\\s{2,}"_s);
    QList<QStringList> rows;
    bool found = false;
    for (const QString &line : text.split(u'\n')) {
        const QStringList columns = line.trimmed().split(gap, Qt::SkipEmptyParts);
        if (found && !columns.isEmpty())
            rows.append(columns);
        found = found || columns.size() > 1;
    }
    return rows;
}

} // namespace

QString wslText(const QByteArray &output)
{
    if (!output.contains('\0'))
        return QString::fromUtf8(output);
    return QStringDecoder(QStringDecoder::Utf16LE).decode(output);
}

QList<WslDistribution> parseInstalledWsl(const QString &list, const QString &running)
{
    QStringList runningNames;
    for (const QString &line : running.split(u'\n'))
        runningNames.append(line.trimmed());
    QList<WslDistribution> distributions;
    for (const QStringList &row : readTable(list)) {
        const bool isDefault = row[0].startsWith(u'*');
        const QString name = isDefault ? row[0].sliced(1).trimmed() : row[0];
        distributions.append({name, row.value(2), isDefault, runningNames.contains(name)});
    }
    return distributions;
}

QList<std::pair<QString, QString>> parseOnlineWsl(const QString &list)
{
    QList<std::pair<QString, QString>> distributions;
    for (const QStringList &row : readTable(list))
        distributions.append({row[0], row.value(1, row[0])});
    return distributions;
}
