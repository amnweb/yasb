#pragma once

#include "core/background.h"

#include <QString>
#include <QStringList>

// Functions for whole folders. Links and junctions inside a folder are treated as files and never followed.
namespace files {

// Returns all files in the folder and its subfolders as sorted relative paths. Throws background::Failure if the folder
// can't be read.
QStringList in(const QString &folder);

// Read or write a whole file. Throw background::Failure on errors.
QByteArray read(const QString &path);
void write(const QString &path, const QByteArray &data);

// Deletes a file or folder. Returns whether it is completely gone.
bool remove(const QString &path);

// Moves a file or folder. to must not exist yet. Throws background::Failure, with a special message if another program
// has the file open.
void move(const QString &from, const QString &to);

// Whether a program has the file open or uses the folder as its working directory
bool isInUse(const QString &path);
// The error to throw in that case
background::Failure inUse(const QString &path);

} // namespace files
