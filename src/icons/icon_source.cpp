#include "icons/icon_source.h"

#include <QByteArray>
#include <QStringList>

namespace {

// In the order of the Kind enum
constexpr QLatin1StringView KINDS[] = {"window"_L1, "process"_L1, "app"_L1, "file"_L1, "stock"_L1};

} // namespace

QString IconSource::url(int revision) const
{
    // Paths and app IDs are encoded as base64, so that they are a single segment of the URL
    const QString value = kind == App || kind == File
                              ? QString::fromLatin1(text.toUtf8().toBase64(QByteArray::Base64UrlEncoding))
                              : QString::number(number);
    return u"image://icon/%1/%2/%3"_s.arg(KINDS[kind], value).arg(revision);
}

std::optional<IconSource> IconSource::fromUrl(const QString &id)
{
    const QStringList parts = id.split(u'/');
    const auto *kind = std::ranges::find(KINDS, parts.first());
    if (kind == std::end(KINDS) || parts.size() < 2)
        return std::nullopt;
    IconSource source{Kind(kind - KINDS), 0, {}};
    bool valid = true;
    if (source.kind == App || source.kind == File) {
        const auto text = QByteArray::fromBase64Encoding(
            parts[1].toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
        valid = bool(text);
        source.text = QString::fromUtf8(text.decoded);
    } else {
        source.number = parts[1].toULongLong(&valid);
    }
    return valid && !source.isEmpty() ? std::optional(source) : std::nullopt;
}
