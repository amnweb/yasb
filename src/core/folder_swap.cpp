#include "core/folder_swap.h"

#include "core/background.h"
#include "core/files.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>

#include <filesystem>

FolderSwap::FolderSwap(const QString &folder, Stays stays)
    : m_stays(std::move(stays))
{
    if (!QDir().mkpath(folder))
        throw background::Failure{u"%1 can't be made"_s.arg(QDir::toNativeSeparators(folder))};
    m_folder = QFileInfo(folder).canonicalFilePath();
    QTemporaryDir work(QFileInfo(m_folder).path() + u"/.yasb-XXXXXX"_s);
    if (!work.isValid())
        throw background::Failure{work.errorString()};
    // The folder can contain links, and Qt's auto-remove would delete what they point to
    work.setAutoRemove(false);
    m_work = work.path();
    QDir().mkpath(fresh());
}

FolderSwap::~FolderSwap()
{
    if (!m_keepWork && !files::remove(m_work))
        qWarning().noquote() << "Could not delete" << m_work;
}

FolderSwap::Tree FolderSwap::treeOf(const QString &folder, const Stays &stays)
{
    namespace fs = std::filesystem;
    Tree tree;
    QStringList waiting{QString()};
    try {
        while (!waiting.isEmpty()) {
            const QString inside = waiting.takeFirst();
            for (const fs::directory_entry &entry :
                 fs::directory_iterator(QDir::toNativeSeparators(folder + u'/' + inside).toStdWString())) {
                const QString name = QString::fromStdWString(entry.path().filename().wstring());
                if (inside.isEmpty() && stays && stays(name))
                    continue;
                if (entry.symlink_status().type() == fs::file_type::directory) {
                    tree.folders.append(inside + name);
                    waiting.append(inside + name + u'/');
                } else {
                    tree.files.append(inside + name);
                }
            }
        }
    } catch (const fs::filesystem_error &error) {
        throw background::Failure{u"%1 can't be read: %2"_s.arg(QDir::toNativeSeparators(folder),
                                                                win::errorText(DWORD(error.code().value())))};
    }
    return tree;
}

void FolderSwap::check() const
{
    const Tree old = treeOf(m_folder, m_stays);
    const QStringList kept = treeOf(fresh()).folders;
    for (const QString &file : old.files) {
        if (files::isInUse(m_folder + u'/' + file))
            throw files::inUse(m_folder + u'/' + file);
    }
    for (const QString &folder : old.folders | std::views::reverse) {
        if (!kept.contains(folder, Qt::CaseInsensitive) && files::isInUse(m_folder + u'/' + folder))
            throw files::inUse(m_folder + u'/' + folder);
    }
}

void FolderSwap::run(const QString &copy)
{
    check();
    const Tree before = treeOf(m_folder, m_stays);
    const QString old = m_work + u"/old"_s;
    QList<std::pair<QString, QString>> moved;
    const auto moveAll = [&](const QStringList &names, const QString &from, const QString &to) {
        for (const QString &name : names) {
            const QString target = to + u'/' + name;
            QDir().mkpath(QFileInfo(target).path());
            files::move(from + u'/' + name, target);
            moved.append({from + u'/' + name, target});
        }
    };
    try {
        moveAll(before.files, m_folder, old);
        moveAll(treeOf(fresh()).files, fresh(), m_folder);
    } catch (const background::Failure &failure) {
        for (const auto &[from, to] : moved | std::views::reverse) {
            try {
                files::move(to, from);
            } catch (const background::Failure &problem) {
                qCritical().noquote() << "Could not move it back -" << problem.text;
                m_keepWork = true;
            }
        }
        if (m_keepWork) {
            throw background::Failure{
                u"%1\nSome of your config could not be moved back. It is in %2, and a copy of all of it is saved at %3."_s
                    .arg(failure.text, QDir::toNativeSeparators(old), QDir::toNativeSeparators(copy))};
        }
        removeEmptyFolders(before.folders);
        throw;
    }
    removeEmptyFolders({});
}

void FolderSwap::removeEmptyFolders(const QStringList &keep) const
{
    for (const QString &folder : treeOf(m_folder, m_stays).folders | std::views::reverse) {
        // Windows refuses to delete folders that aren't empty, so folders with remaining files are skipped
        if (!keep.contains(folder))
            QDir().rmdir(m_folder + u'/' + folder);
    }
}
