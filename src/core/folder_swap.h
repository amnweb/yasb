#pragma once

#include <QString>
#include <QStringList>

#include <functional>

// Replaces all files in a folder, or none of them if something fails. Files are moved one by one, because Windows can't
// move a folder that is the working directory of a terminal. Links in the folder are treated as files. All functions
// throw background::Failure.
class FolderSwap
{
public:
    // Returns true for the names of files and folders that must not be replaced, for example .git. Only called for the
    // top level of the folder.
    using Stays = std::function<bool(const QString &name)>;

    // Creates the working folder for the new files next to the folder. If the folder is a link, it is created next to
    // its target.
    FolderSwap(const QString &folder, Stays stays);
    // Deletes the working folder, unless it still contains files that could not be restored
    ~FolderSwap();
    Q_DISABLE_COPY_MOVE(FolderSwap)

    // Put the new files here
    QString fresh() const { return m_work + u"/new"_s; }

    // Throws if a file is in use, or if a folder is in use that doesn't exist in the new files
    void check() const;
    // Replaces the files. If this fails, the old files are restored. copy is a ZIP file with all old files, which is
    // mentioned in the error message if they can't be restored.
    void run(const QString &copy);

private:
    struct Tree
    {
        QStringList files;
        // Parent folders come first
        QStringList folders;
    };
    static Tree treeOf(const QString &folder, const Stays &stays = {});
    void removeEmptyFolders(const QStringList &keep) const;

    QString m_folder;
    Stays m_stays;
    QString m_work;
    bool m_keepWork = false;
};
