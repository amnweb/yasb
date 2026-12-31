#include "services/quick_launch/search_result.h"

#include "core/paths.h"

QVariantMap Preview::toMap() const
{
    if (kind == None)
        return {};
    static const QStringList KINDS{QString(), u"text"_s, u"image"_s, u"edit"_s};
    QVariantMap map{{u"kind"_s, KINDS[kind]}, {u"title"_s, title}, {u"subtitle"_s, subtitle}};
    if (kind == Text) {
        map[u"text"_s] = text;
        map[u"icon"_s] = icon;
    } else if (kind == Image) {
        map[u"image_data"_s] = image;
    } else {
        QVariantList items;
        for (const Field &field : fields) {
            items.append(QVariantMap{{u"id"_s, field.id},
                                     {u"type"_s, field.type},
                                     {u"label"_s, field.label},
                                     {u"placeholder"_s, field.placeholder},
                                     {u"value"_s, field.value}});
        }
        map[u"fields"_s] = items;
        map[u"action"_s] = action;
    }
    // Label and value one after the other, for a grid with two columns
    QStringList cells;
    for (const auto &[label, value] : metadata)
        cells << label << value;
    map[u"metadata"_s] = cells;
    return map;
}

QString svgUrl(const QString &svg)
{
    return u"data:image/svg+xml;base64,"_s + QString::fromLatin1(svg.toUtf8().toBase64());
}

QString pngUrl(const QByteArray &png)
{
    return u"data:image/png;base64,"_s + QString::fromLatin1(png.toBase64());
}

QString imageUrl(const QString &icon)
{
    if (icon.trimmed().startsWith(u"<svg"_s))
        return svgUrl(icon);
    return QFileInfo(icon).isFile() ? QUrl::fromLocalFile(icon).toString() : QString();
}

QString quickLaunchIcon(const QString &name)
{
    static const QString folder = QUrl::fromLocalFile(paths::qmlDir()).toString()
                                  + u"/Yasb/Widgets/QuickLaunch/icons/"_s;
    return folder + name + u".svg"_s;
}
