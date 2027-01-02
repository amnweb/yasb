#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <utility>

namespace dotenv {

using Lookup = std::function<QString(const QString &)>;

// Parses a .env file with lines such as NAME=value. Supports export, quotes, comments and ${NAME:-default}.
QList<std::pair<QString, QString>> parse(const QString &text, const Lookup &environment);

// Loads the .env file in the config folder. Variables that are already set are not changed.
void load();
// The names of the variables set by load()
QStringList loadedNames();

} // namespace dotenv
