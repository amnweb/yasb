#include "services/wallpapers/wallpaper_files.h"

#include "win/windows.h"

#include <QDir>
#include <QDirListing>

#include <shlwapi.h>

namespace {

// Some builds before 26220 also support it after an update
bool canUseWebp()
{
    DWORD update = 0, size = sizeof update;
    RegGetValueW(HKEY_LOCAL_MACHINE, LR"(SOFTWARE\Microsoft\Windows NT\CurrentVersion)", L"UBR", RRF_RT_REG_DWORD,
                 nullptr, &update, &size);
    return (win::build() >= 26220 && update >= 7653) || (win::build() >= 26100 && update >= 8037);
}

} // namespace

QStringList wallpaper_files::types()
{
    static const QStringList types = [] {
        QStringList endings{u"png"_s, u"jpg"_s, u"jpeg"_s, u"gif"_s, u"bmp"_s, u"tif"_s, u"tiff"_s};
        if (canUseWebp())
            endings.append(u"webp"_s);
        return endings;
    }();
    return types;
}

QStringList wallpaper_files::in(const QStringList &folders)
{
    QStringList patterns;
    for (const QString &type : types())
        patterns.append(u"*."_s + type);
    QStringList files;
    using Flag = QDirListing::IteratorFlag;
    for (const QString &folder : folders) {
        for (const auto &file : QDirListing(folder, patterns, Flag::FilesOnly | Flag::Recursive | Flag::IncludeHidden))
            files.append(QDir::toNativeSeparators(QDir::cleanPath(file.absoluteFilePath())));
    }
    std::ranges::sort(
        files, [](const QString &a, const QString &b) { return StrCmpLogicalW(win::wide(a), win::wide(b)) < 0; });
    // A folder can be inside another one in the list
    files.removeDuplicates();
    return files;
}
