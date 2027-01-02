#include "win/system/sqlite.h"

#include <QUrl>

#include <windows.h>
// SQLite is part of Windows, so YASB doesn't need its own copy
#include <winsqlite/winsqlite3.h>

#include <memory>
#include <stdexcept>

namespace {

struct Close
{
    void operator()(sqlite3 *database) const { sqlite3_close(database); }
    void operator()(sqlite3_stmt *statement) const { sqlite3_finalize(statement); }
};

} // namespace

QList<QStringList> win::querySqlite(const QString &path, const QString &query)
{
    sqlite3 *opened = nullptr;
    const QByteArray address = QUrl::fromLocalFile(path).toEncoded() + "?mode=ro";
    int result = sqlite3_open_v2(address.constData(), &opened, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr);
    const std::unique_ptr<sqlite3, Close> database(opened);
    const auto check = [&](int wanted) {
        if (result != wanted)
            throw std::runtime_error(sqlite3_errmsg(database.get()));
    };
    check(SQLITE_OK);
    // The other program could be writing to the database
    sqlite3_busy_timeout(database.get(), 500);
    sqlite3_stmt *prepared = nullptr;
    result = sqlite3_prepare_v2(database.get(), query.toUtf8().constData(), -1, &prepared, nullptr);
    const std::unique_ptr<sqlite3_stmt, Close> statement(prepared);
    check(SQLITE_OK);
    QList<QStringList> rows;
    while ((result = sqlite3_step(statement.get())) == SQLITE_ROW) {
        QStringList row;
        for (int column = 0; column < sqlite3_column_count(statement.get()); ++column) {
            const auto *text = reinterpret_cast<const char *>(sqlite3_column_text(statement.get(), column));
            row.append(QString::fromUtf8(text, text != nullptr ? sqlite3_column_bytes(statement.get(), column) : 0));
        }
        rows.append(row);
    }
    check(SQLITE_DONE);
    return rows;
}
