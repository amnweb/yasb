#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace win {

// Runs a query on the SQLite database of another program and returns all columns as text. The database is not changed.
// Throws std::runtime_error if it can't be read.
QList<QStringList> querySqlite(const QString &path, const QString &query);

} // namespace win
