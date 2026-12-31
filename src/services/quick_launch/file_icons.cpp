#include "services/quick_launch/file_icons.h"

#include "services/quick_launch/search_result.h"

#include <QHash>
#include <QStringList>

QString fileIcon(const QString &name, bool isFolder)
{
    static const QHash<QString, QString> icons = [] {
        QHash<QString, QString> byExtension;
        for (const auto &[icon, extensions] : std::initializer_list<std::pair<QString, QString>>{
                 {u"text"_s, u"txt log md rtf doc docx odt tex epub env"_s},
                 {u"pdf"_s, u"pdf"_s},
                 {u"image"_s, u"png jpg jpeg gif bmp svg webp ico tiff tif heic avif raw"_s},
                 {u"video"_s, u"mp4 mkv avi mov wmv flv webm m4v mpg mpeg 3gp"_s},
                 {u"audio"_s, u"mp3 wav flac aac ogg wma m4a opus mid midi"_s},
                 {u"code"_s,
                  u"py pyw js mjs cjs ts jsx tsx c cpp cc cxx h hpp cs java class go rs rb php html htm css "
                  "scss sass less json xml yaml yml toml ini cfg sh bash zsh bat cmd ps1 psm1 psd1 vue svelte "
                  "dart swift kt kts qml"_s},
                 {u"archive"_s, u"zip rar 7z tar gz bz2 xz zst cab"_s},
                 {u"spreadsheet"_s, u"xls xlsx csv ods"_s},
                 {u"presentation"_s, u"ppt pptx odp"_s},
                 {u"database"_s, u"db sqlite mdb accdb sql"_s},
                 {u"font"_s, u"ttf otf woff woff2"_s},
                 {u"exe"_s, u"exe msi dll sys"_s},
                 {u"disc"_s, u"iso img vhd vhdx"_s}}) {
            for (const QString &extension : extensions.split(u' '))
                byExtension.insert(extension, icon);
        }
        return byExtension;
    }();
    return quickLaunchIcon(isFolder ? u"folder"_s : icons.value(name.section(u'.', -1).toLower(), u"file"_s));
}
