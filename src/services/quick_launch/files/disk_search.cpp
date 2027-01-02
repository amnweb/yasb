#include "services/quick_launch/files/disk_search.h"

#include "win/windows.h"

#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>

#include <deque>

namespace {

struct FindCloser
{
    using pointer = HANDLE;
    void operator()(HANDLE find) const { FindClose(find); }
};

// Folders of Windows and programs that don't contain files of the user
bool isSkippedFolder(const QString &name)
{
    static const QSet<QString> names{
        u"windows"_s,
        u"boot"_s,
        u"recovery"_s,
        u"perflogs"_s,
        u"config.msi"_s,
        u"msocache"_s,
        u"documents and settings"_s,
        u"system volume information"_s,
        u"programdata"_s,
        u"windows.old"_s,
        u"node_modules"_s,
        u"__pycache__"_s,
        u".git"_s,
        u".svn"_s,
        u".hg"_s,
        u".tox"_s,
        u".nox"_s,
        u".mypy_cache"_s,
        u".pytest_cache"_s,
        u".ruff_cache"_s,
        u"site-packages"_s,
        u"dist-packages"_s,
        u".venv"_s,
        u"venv"_s,
        u"env"_s,
        u".gradle"_s,
        u".maven"_s,
        u".cargo"_s,
        u".rustup"_s,
        u".cache"_s,
        u".tmp"_s,
        u".temp"_s,
        u".vs"_s,
        u".idea"_s,
        u".vscode"_s,
    };
    return name.startsWith(u'$') || names.contains(name.toLower());
}

bool isSkippedFile(const QString &name)
{
    static const QSet<QString> names{
        u"pagefile.sys"_s,   u"swapfile.sys"_s, u"hiberfil.sys"_s, u"bootmgr"_s,
        u"bootmgr.efi"_s,    u"bootnxt"_s,      u"ntldr"_s,        u"ntuser.dat"_s,
        u"ntuser.dat.log"_s, u"ntuser.ini"_s,   u"usrclass.dat"_s, u"usrclass.dat.log"_s,
        u"desktop.ini"_s,    u"thumbs.db"_s,
    };
    return names.contains(name.toLower());
}

// The folders of the user, then the internal drives, then all other folders of the user
std::deque<QString> startFolders()
{
    std::deque<QString> folders;
    for (const auto location :
         {QStandardPaths::DesktopLocation, QStandardPaths::DownloadLocation, QStandardPaths::DocumentsLocation,
          QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation, QStandardPaths::MusicLocation})
        folders.push_back(QStandardPaths::writableLocation(location));
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        const QString drive = QChar(u'A' + i) + u":\\"_s;
        if ((drives & (1U << i)) != 0 && GetDriveTypeW(win::wide(drive)) == DRIVE_FIXED)
            folders.push_back(drive);
    }
    folders.push_back(QDir::homePath());
    return folders;
}

} // namespace

QList<FoundFile> searchDisk(const QString &typed, int most, const Cancelled &cancelled)
{
    static const QRegularExpression inFolder(uR"(^([a-z]:(?:[\\/](?:[^\\/]+[\\/])*)?)\s+(.+)$)"_s,
                                             QRegularExpression::CaseInsensitiveOption);
    QString query = typed;
    std::deque<QString> folders;
    if (const auto match = inFolder.match(typed); match.hasMatch()) {
        const QString folder = match.captured(1).size() == 2 ? match.captured(1) + u'/' : match.captured(1);
        if (QFileInfo(folder).isDir()) {
            folders = {folder};
            query = match.captured(2);
        }
    }
    if (folders.empty())
        folders = startFolders();
    const bool hasWildcards = query.contains(u'*') || query.contains(u'?');
    const QRegularExpression pattern(
        u'^' + QRegularExpression::escape(query).replace(u"\\*"_s, u".*"_s).replace(u"\\?"_s, u"."_s) + u'$',
        QRegularExpression::CaseInsensitiveOption);
    const auto matches = [&](const QString &name) {
        return hasWildcards ? pattern.match(name).hasMatch() : name.contains(query, Qt::CaseInsensitive);
    };

    QList<FoundFile> found;
    // The folders of the user would be found again on their drive
    QSet<QString> visited;
    while (!folders.empty()) {
        QString folder = QDir::toNativeSeparators(folders.front());
        folders.pop_front();
        if (!folder.endsWith(u'\\'))
            folder += u'\\';
        if (visited.contains(folder.toLower()))
            continue;
        visited.insert(folder.toLower());
        WIN32_FIND_DATAW data;
        // The prefix allows paths with more than 260 characters
        const HANDLE first = FindFirstFileExW(win::wide(u"\\\\?\\"_s + folder + u'*'), FindExInfoBasic, &data,
                                              FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        // For example a folder the user has no access to
        if (first == INVALID_HANDLE_VALUE)
            continue;
        const std::unique_ptr<HANDLE, FindCloser> find(first);
        do {
            if (cancelled)
                return {};
            const QString name = QString::fromWCharArray(data.cFileName);
            const bool isFolder = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            const DWORD unwanted = isFolder ? FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN : FILE_ATTRIBUTE_SYSTEM;
            if ((data.dwFileAttributes & unwanted) != 0 || name == u"." || name == u".."
                || (isFolder ? isSkippedFolder(name) : isSkippedFile(name)))
                continue;
            const QString path = folder + name;
            // Don't follow links, because they can point to a parent folder
            if (isFolder && (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
                folders.push_back(path);
            if (!matches(name) || std::ranges::find(found, path, &FoundFile::path) != found.end())
                continue;
            found.append({path, isFolder, isFolder ? 0 : (qint64(data.nFileSizeHigh) << 32) | data.nFileSizeLow});
            if (found.size() == most)
                return found;
        } while (FindNextFileW(find.get(), &data));
    }
    return found;
}
