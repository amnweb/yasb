#pragma once

#include "services/quick_launch/search_result.h"

#include <QDateTime>

// Formats 1234567.5 as 1,234,567.50. This doesn't depend on the language of Windows.
QString grouped(double value, int decimals);
// Converts 2.500 to 2.5 and 2.000 to 2
QString withoutZeros(QString number);
// For example 1.5 MB
QString sizeText(qint64 bytes);
// Returns a relative time such as just now, 5m ago, 3h ago or 2 days ago. After a month, it returns the date.
QString timeAgo(const QDateTime &time);

// A tool of a provider with several tools. Its ID is typed first, for example dev hash hello.
struct Tool
{
    // The text to type
    QString id;
    QString name;
    QString description;
};
// Returns a result for every tool that contains the text. Selecting it types its ID.
QList<SearchResult> toolRows(const QList<Tool> &tools, const QString &icon, const QString &text = {});
// Returns the first word in lowercase and the rest of the text
std::pair<QString, QString> splitCommand(const QString &text);
