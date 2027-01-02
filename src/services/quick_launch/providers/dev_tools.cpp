#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QUuid>

namespace {

const QList<Tool> &tools()
{
    static const QList<Tool> all{
        {u"uuid"_s, u"UUID Generator"_s, u"Generate random UUID v4 values"_s},
        {u"hash"_s, u"Hash Generator"_s, u"MD5, SHA1, SHA256, SHA512 hashes of text"_s},
        {u"base64"_s, u"Base64 Encode/Decode"_s, u"Encode or decode Base64 strings"_s},
        {u"url"_s, u"URL Encode/Decode"_s, u"Percent-encode or decode URL strings"_s},
        {u"jwt"_s, u"JWT Decoder"_s, u"Decode JWT token payload (no verification)"_s},
        {u"lorem"_s, u"Lorem Ipsum"_s, u"Generate placeholder text"_s},
        {u"ts"_s, u"Timestamp Converter"_s, u"Convert between unix timestamps and dates"_s},
        {u"pw"_s, u"Password Generator"_s, u"Generate secure random passwords"_s},
    };
    return all;
}

// Uses the cryptographic random number generator of Windows
int randomBelow(int end)
{
    return int(QRandomGenerator::system()->bounded(end));
}

QString randomLetters(const QString &letters, int count)
{
    QString text;
    for (int i = 0; i < count; ++i)
        text.append(letters[randomBelow(int(letters.size()))]);
    return text;
}

QString randomSentence(int words)
{
    static const QStringList all =
        u"lorem ipsum dolor sit amet consectetur adipiscing elit sed do eiusmod tempor incididunt ut labore et dolore "
        "magna aliqua ut enim ad minim veniam quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo "
        "consequat duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla "
        "pariatur "
        "excepteur sint occaecat cupidatat non proident sunt in culpa qui officia deserunt mollit anim id est laborum"_s
            .split(u' ');
    QStringList chosen;
    for (int i = 0; i < words; ++i)
        chosen.append(all[randomBelow(int(all.size()))]);
    chosen[0][0] = chosen[0][0].toUpper();
    return chosen.join(u' ') + u'.';
}

QString randomParagraph()
{
    QStringList sentences;
    for (int i = 4 + randomBelow(5); i > 0; --i)
        sentences.append(randomSentence(6 + randomBelow(10)));
    return sentences.join(u' ');
}

QString shortened(const QString &text)
{
    return text.size() > 80 ? text.first(80) + u"..."_s : text;
}

SearchResult hint(const QString &title, const QString &description)
{
    return {.title = title, .description = description, .icon = quickLaunchIcon(u"dev-tools"_s)};
}

// Selecting the result copies text, or title if text is empty
SearchResult row(const QString &title, const QString &description, const QString &text = {})
{
    SearchResult result = hint(title, description);
    result.data[u"text"_s] = text.isEmpty() ? title : text;
    result.actions = {{u"copy"_s, u"Copy to clipboard"_s}};
    return result;
}

QList<SearchResult> uuids(const QString &text)
{
    QList<SearchResult> rows;
    bool isNumber = false;
    const int count = text.toInt(&isNumber);
    for (int i = 0; i < (isNumber ? std::clamp(count, 1, 20) : 5); ++i)
        rows.append(row(QUuid::createUuid().toString(QUuid::WithoutBraces), u"Click to copy UUID v4"_s));
    return rows;
}

QList<SearchResult> hashes(const QString &text)
{
    if (text.isEmpty())
        return {hint(u"Type text after 'hash'"_s, u"e.g. dev hash hello world"_s)};
    QList<SearchResult> rows;
    for (const auto &[name, algorithm] : std::initializer_list<std::pair<QString, QCryptographicHash::Algorithm>>{
             {u"MD5"_s, QCryptographicHash::Md5},
             {u"SHA1"_s, QCryptographicHash::Sha1},
             {u"SHA256"_s, QCryptographicHash::Sha256},
             {u"SHA512"_s, QCryptographicHash::Sha512}})
        rows.append(row(QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), algorithm).toHex()),
                        name + u" - Click to copy"_s));
    return rows;
}

QList<SearchResult> base64(const QString &text)
{
    if (text.isEmpty())
        return {hint(u"Type text after 'base64'"_s, u"Encodes to Base64. Paste Base64 to decode."_s)};
    QList<SearchResult> rows{row(QString::fromLatin1(text.toUtf8().toBase64()), u"Base64 Encoded - Click to copy"_s)};
    const auto decoded = QByteArray::fromBase64Encoding(text.toUtf8(), QByteArray::AbortOnBase64DecodingErrors);
    if (decoded && !(*decoded).isEmpty() && QUtf8StringView(*decoded).isValidUtf8())
        rows.append(row(QString::fromUtf8(*decoded), u"Base64 Decoded - Click to copy"_s));
    return rows;
}

QList<SearchResult> urls(const QString &text)
{
    if (text.isEmpty())
        return {hint(u"Type text after 'url'"_s, u"URL encode/decode a string"_s)};
    QList<SearchResult> rows{row(QString::fromLatin1(QUrl::toPercentEncoding(text)), u"URL Encoded - Click to copy"_s)};
    if (const QString decoded = QUrl::fromPercentEncoding(text.toUtf8()); decoded != text)
        rows.append(row(decoded, u"URL Decoded - Click to copy"_s));
    return rows;
}

QList<SearchResult> token(const QString &text)
{
    if (text.isEmpty())
        return {hint(u"Paste a JWT token after 'jwt'"_s, u"Decodes the payload (no verification)"_s)};
    const QStringList parts = text.split(u'.');
    if (parts.size() < 2)
        return {hint(u"Invalid JWT"_s, u"Expected header.payload.signature format"_s)};
    const QJsonDocument payload = QJsonDocument::fromJson(
        QByteArray::fromBase64(parts[1].toUtf8(), QByteArray::Base64UrlEncoding));
    if (!payload.isObject())
        return {hint(u"Failed to decode JWT"_s, u"Make sure the token is valid"_s)};
    QList<SearchResult> rows{
        row(u"JWT Payload"_s, u"Click to copy decoded JSON"_s, QString::fromUtf8(payload.toJson()).trimmed())};
    const QJsonObject fields = payload.object();
    for (auto field = fields.begin(); field != fields.end(); ++field) {
        const QJsonValue content = field.value();
        const QString value = content.isString() ? content.toString()
                                                 : QString::fromUtf8(content.toJson(QJsonValue::JsonFormat::Compact));
        const bool isTime = content.isDouble() && QStringList{u"exp"_s, u"iat"_s, u"nbf"_s}.contains(field.key());
        const QString time = isTime ? QDateTime::fromSecsSinceEpoch(content.toInteger(), QTimeZone::UTC)
                                          .toString(u" (yyyy-MM-dd HH:mm:ss UTC)"_s)
                                    : QString();
        rows.append(row(field.key() + u": "_s + value + time, u"Click to copy value"_s, value));
    }
    return rows;
}

QList<SearchResult> placeholders(const QString &)
{
    QList<SearchResult> rows;
    for (const int count : {1, 2, 3, 5}) {
        QStringList paragraphs;
        for (int i = 0; i < count; ++i)
            paragraphs.append(randomParagraph());
        const QString text = paragraphs.join(u"\n\n"_s);
        rows.append(
            row(count == 1 ? u"1 paragraph"_s : u"%1 paragraphs"_s.arg(count), shortened(paragraphs.first()), text));
    }
    for (const int count : {10, 25, 50}) {
        const QString text = randomSentence(count);
        rows.append(row(u"%1 words"_s.arg(count), shortened(text), text));
    }
    return rows;
}

QList<SearchResult> timestamps(const QString &text)
{
    const QString pattern = u"yyyy-MM-dd HH:mm:ss"_s;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QString seconds = QString::number(now.toSecsSinceEpoch()),
                  milliseconds = QString::number(now.toMSecsSinceEpoch());
    QList<SearchResult> rows{
        row(u"Now: "_s + seconds, now.toString(pattern) + u" UTC"_s, seconds),
        row(u"Now (ms): "_s + milliseconds, u"Millisecond timestamp"_s, milliseconds),
        row(u"ISO 8601: "_s + now.toString(Qt::ISODateWithMs), u"Click to copy"_s, now.toString(Qt::ISODateWithMs)),
    };
    bool isNumber = false;
    double value = text.toDouble(&isNumber);
    if (isNumber) {
        // Only a time in milliseconds can be this large
        if (value > 1e12)
            value /= 1000;
        const QDateTime time = QDateTime::fromMSecsSinceEpoch(qint64(value * 1000), QTimeZone::UTC);
        if (!time.isValid() || std::abs(value) > 1e11)
            return rows;
        const QString utc = time.toString(pattern), local = time.toLocalTime().toString(pattern),
                      iso = time.toString(Qt::ISODate);
        rows << row(u"UTC: "_s + utc, u"Unix %1 - Click to copy"_s.arg(qint64(value)), utc + u" UTC"_s)
             << row(u"Local: "_s + local, u"Local timezone - Click to copy"_s, local)
             << row(u"ISO: "_s + iso, u"Click to copy ISO 8601"_s, iso);
        return rows;
    }
    for (const QString &format : {pattern, u"yyyy-MM-dd"_s, u"yyyy/MM/dd HH:mm:ss"_s, u"yyyy/MM/dd"_s}) {
        QDateTime time = QDateTime::fromString(text, format);
        if (!time.isValid())
            continue;
        time.setTimeZone(QTimeZone::UTC);
        const QString unix = QString::number(time.toSecsSinceEpoch());
        rows << row(u"Unix: "_s + unix, u"From %1 - Click to copy"_s.arg(text), unix)
             << row(u"Milliseconds: %1000"_s.arg(unix), u"Click to copy"_s, unix + u"000"_s);
        break;
    }
    return rows;
}

QList<SearchResult> passwords(const QString &text)
{
    const QString lower = u"abcdefghijklmnopqrstuvwxyz"_s, plain = lower + lower.toUpper() + u"0123456789"_s;
    bool isNumber = false;
    const int typed = text.toInt(&isNumber), length = isNumber ? std::clamp(typed, 4, 128) : 16;
    QStringList words;
    for (int i = 0; i < 4; ++i)
        words.append(randomLetters(lower, 4 + randomBelow(4)));
    return {
        row(randomLetters(plain + uR"(!"#$%&'()*+,-./:;<=>?@[\]^_`{|}~)"_s, length),
            u"Full (%1 chars) - letters, digits, symbols"_s.arg(length)),
        row(randomLetters(plain, length), u"Alphanumeric (%1 chars) - letters, digits"_s.arg(length)),
        row(randomLetters(u"0123456789abcdef"_s, length), u"Hex (%1 chars)"_s.arg(length)),
        row(words.join(u'-'), u"Passphrase - 4 random words"_s),
    };
}

class DevTools : public Provider
{
public:
    using Provider::Provider;

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        static const QHash<QString, QList<SearchResult> (*)(const QString &)> makers{
            {u"uuid"_s, uuids}, {u"hash"_s, hashes},        {u"base64"_s, base64}, {u"url"_s, urls},
            {u"jwt"_s, token},  {u"lorem"_s, placeholders}, {u"ts"_s, timestamps}, {u"pw"_s, passwords},
        };
        const auto [tool, rest] = splitCommand(text);
        if (const auto make = makers.value(tool))
            return make(rest);
        const QList<SearchResult> rows = toolRows(tools(), quickLaunchIcon(u"dev-tools"_s), text);
        return rows.isEmpty() ? toolRows(tools(), quickLaunchIcon(u"dev-tools"_s)) : rows;
    }

    Outcome open(const SearchResult &result) override
    {
        if (!result.data.contains(u"text"_s))
            return Stay;
        copy(result.data[u"text"_s].toString());
        return Close;
    }

    Outcome runAction(const QString &, const SearchResult &result) override { return open(result); }
};

} // namespace

Provider *makeDevTools(const ProviderSettings &settings)
{
    return new DevTools(settings);
}
