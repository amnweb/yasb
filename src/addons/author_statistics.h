#pragma once

#include <QDate>
#include <QJsonObject>
#include <QVariantMap>

namespace addons {

// The data for an author's page: the installs of all their addons by day and by week, and a row for each addon with its
// rank. addons are the rows of the window, and stats is the result of Repository::statistics().
QVariantMap authorStatistics(const QString &author, const QVariantList &addons, const QJsonObject &stats);

} // namespace addons
