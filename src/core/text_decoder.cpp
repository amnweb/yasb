#include "core/text_decoder.h"

#include "win/windows.h"

#include <QSettings>
#include <QStringDecoder>

namespace {

// Not a real code page. Tries UTF-8 first and uses CP_OEMCP if the text isn't valid UTF-8.
constexpr unsigned ANY = 0xFFFFFFFF;
constexpr unsigned UTF16_LITTLE = 1200, UTF16_BIG = 1201;

QString decodeCodePage(QByteArrayView data, unsigned codePage)
{
    const int size = MultiByteToWideChar(codePage, 0, data.data(), int(data.size()), nullptr, 0);
    QString text(size, Qt::Uninitialized);
    MultiByteToWideChar(codePage, 0, data.data(), int(data.size()), reinterpret_cast<wchar_t *>(text.data()), size);
    return text;
}

// Looks up a code page by the names registered in Windows
unsigned registeredCodePage(const QString &name)
{
    const QSettings charsets(uR"(HKEY_CLASSES_ROOT\MIME\Database\Charset)"_s, QSettings::NativeFormat);
    const QString alias = charsets.value(name + u"/AliasForCharset"_s).toString();
    return charsets.value((alias.isEmpty() ? name : alias) + u"/InternetEncoding"_s).toUInt();
}

} // namespace

std::optional<TextDecoder> TextDecoder::forName(const QString &name)
{
    if (name.isEmpty())
        return TextDecoder(ANY);
    const QString plain = name.toLower().remove(u'-').remove(u'_').remove(u' ');
    static const QHash<QString, unsigned> known{
        {u"utf8"_s, CP_UTF8},
        {u"utf16"_s, UTF16_LITTLE},
        {u"utf16le"_s, UTF16_LITTLE},
        {u"utf16be"_s, UTF16_BIG},
        {u"oem"_s, GetOEMCP()},
        {u"ansi"_s, GetACP()},
        {u"mbcs"_s, GetACP()},
        {u"ascii"_s, 20127},
        {u"latin1"_s, 28591},
        {u"iso88591"_s, 28591},
        {u"gbk"_s, 936},
        {u"shiftjis"_s, 932},
        {u"eucjp"_s, 20932},
        {u"euckr"_s, 51949},
    };
    unsigned codePage = known.value(plain);
    if (codePage == 0 && plain.startsWith(u"cp"_s))
        codePage = plain.sliced(2).toUInt();
    if (codePage == 0)
        codePage = plain.toUInt();
    if (codePage == 0)
        codePage = registeredCodePage(name);
    if (codePage == UTF16_LITTLE || codePage == UTF16_BIG || IsValidCodePage(codePage))
        return TextDecoder(codePage);
    return std::nullopt;
}

QString TextDecoder::decode(QByteArrayView data) const
{
    switch (m_codePage) {
    case UTF16_LITTLE:
        return QStringDecoder(QStringDecoder::Utf16LE).decode(data);
    case UTF16_BIG:
        return QStringDecoder(QStringDecoder::Utf16BE).decode(data);
    case CP_UTF8:
        return QStringDecoder(QStringDecoder::Utf8).decode(data);
    case ANY: {
        QStringDecoder utf8(QStringDecoder::Utf8);
        const QString text = utf8.decode(data);
        return utf8.hasError() ? decodeCodePage(data, GetOEMCP()) : text;
    }
    }
    return decodeCodePage(data, m_codePage);
}
