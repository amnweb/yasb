#include "core/files.h"

#include <QDir>
#include <QSaveFile>

#include <filesystem>

namespace {

std::filesystem::path native(const QString &path)
{
    return QDir::toNativeSeparators(path).toStdWString();
}

background::Failure failure(const QString &path, const QString &why)
{
    return {u"%1: %2"_s.arg(QDir::toNativeSeparators(path), why)};
}

} // namespace

QStringList files::in(const QString &folder)
{
    std::error_code error;
    QStringList found;
    const std::filesystem::path root = native(folder);
    for (std::filesystem::recursive_directory_iterator entry(root, error), end; !error && entry != end;
         entry.increment(error)) {
        if (entry->is_regular_file(error))
            found.append(QString::fromStdWString(entry->path().lexically_relative(root).generic_wstring()));
    }
    if (error)
        throw failure(folder, win::errorText(DWORD(error.value())));
    found.sort();
    return found;
}

QByteArray files::read(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        throw failure(path, file.errorString());
    const QByteArray data = file.readAll();
    if (file.error() != QFile::NoError)
        throw failure(path, file.errorString());
    return data;
}

void files::write(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        throw failure(path, file.errorString());
}

bool files::remove(const QString &path)
{
    std::error_code error;
    std::filesystem::remove_all(native(path), error);
    return !error;
}

void files::move(const QString &from, const QString &to)
{
    if (MoveFileExW(win::wide(QDir::toNativeSeparators(from)), win::wide(QDir::toNativeSeparators(to)), 0))
        return;
    const DWORD error = GetLastError();
    if (error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION)
        throw inUse(from);
    throw failure(from, win::errorText(error));
}

bool files::isInUse(const QString &path)
{
    // Renaming it to its own name changes nothing, but Windows still checks whether it could be moved
    const QString native = QDir::toNativeSeparators(path);
    return !MoveFileExW(win::wide(native), win::wide(native), 0) && GetLastError() == ERROR_SHARING_VIOLATION;
}

background::Failure files::inUse(const QString &path)
{
    return {u"%1 is in use, so nothing was changed.\nClose every program that has a file or folder in it open, such as "
            "File Explorer, a terminal or an editor, and try again."_s.arg(QDir::toNativeSeparators(path))};
}
