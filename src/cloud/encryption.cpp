#include "cloud/encryption.h"

#include "core/background.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QtEndian>

#include <bcrypt.h>

using background::Failure;

namespace {

constexpr char MAGIC[] = "YASBSNAP";
constexpr quint16 VERSION = 1;
constexpr QLatin1StringView ALGORITHM = "AES-256-GCM/STREAM"_L1;

constexpr int KEY_SIZE = 32, NONCE_SIZE = 12, TAG_SIZE = 16, PREFIX_SIZE = 7;

// No header or plan needs more, so a damaged file can't make us allocate too much memory
constexpr quint32 MOST_HEADER = 64 * 1024;
constexpr qint64 MOST_FRAMES = 1 << 24, MOST_FRAME_SIZE = 64 * 1024 * 1024;

// STATUS_AUTH_TAG_MISMATCH. It is defined in ntstatus.h, which conflicts with windows.h.
constexpr NTSTATUS AUTH_TAG_MISMATCH = NTSTATUS(0xC000A002);

const QString DAMAGED = u"The backup can't be opened: it was changed or is not complete, or the key is another one."_s;

uchar *bytes(const QByteArray &data)
{
    return reinterpret_cast<uchar *>(const_cast<char *>(data.constData()));
}

void check(NTSTATUS status, const char *what)
{
    if (status == AUTH_TAG_MISMATCH)
        throw Failure{DAMAGED};
    if (!BCRYPT_SUCCESS(status))
        throw Failure{u"%1 failed: %2"_s.arg(QLatin1StringView(what)).arg(ulong(status), 8, 16, '0'_L1)};
}

QByteArray randomBytes(int size)
{
    QByteArray data(size, Qt::Uninitialized);
    check(BCryptGenRandom(nullptr, bytes(data), ULONG(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG), "BCryptGenRandom");
    return data;
}

// AES-256-GCM with the crypto API of Windows (CNG)
class Key
{
public:
    explicit Key(const QByteArray &key)
    {
        if (key.size() != KEY_SIZE)
            throw Failure{u"The key of the backups is damaged. Sign out and in again."_s};
        check(BCryptGenerateSymmetricKey(BCRYPT_AES_GCM_ALG_HANDLE, &m_key, nullptr, 0, bytes(key), KEY_SIZE, 0),
              "BCryptGenerateSymmetricKey");
    }
    ~Key() { BCryptDestroyKey(m_key); }
    Q_DISABLE_COPY_MOVE(Key)

    // The result ends with the tag. A nonce must never be used twice with the same key.
    QByteArray encrypt(const QByteArray &data, const QByteArray &nonce, const QByteArray &authenticated) const
    {
        QByteArray result(data.size() + TAG_SIZE, Qt::Uninitialized);
        auto info = infoFor(nonce, authenticated, bytes(result) + data.size());
        ULONG size = 0;
        check(BCryptEncrypt(m_key, bytes(data), ULONG(data.size()), &info, nullptr, 0, bytes(result),
                            ULONG(data.size()), &size, 0),
              "BCryptEncrypt");
        return result;
    }

    QByteArray decrypt(const QByteArray &data, const QByteArray &nonce, const QByteArray &authenticated) const
    {
        const qsizetype length = data.size() - TAG_SIZE;
        QByteArray result(length, Qt::Uninitialized);
        auto info = infoFor(nonce, authenticated, bytes(data) + length);
        ULONG size = 0;
        check(
            BCryptDecrypt(m_key, bytes(data), ULONG(length), &info, nullptr, 0, bytes(result), ULONG(length), &size, 0),
            "BCryptDecrypt");
        return result;
    }

private:
    static BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO infoFor(const QByteArray &nonce, const QByteArray &authenticated,
                                                         uchar *tag)
    {
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = bytes(nonce);
        info.cbNonce = ULONG(nonce.size());
        info.pbAuthData = bytes(authenticated);
        info.cbAuthData = ULONG(authenticated.size());
        info.pbTag = tag;
        info.cbTag = TAG_SIZE;
        return info;
    }

    BCRYPT_KEY_HANDLE m_key = nullptr;
};

// The parameters to encrypt one frame
struct Frame
{
    QByteArray nonce;
    QByteArray authenticated;

    Frame(const QByteArray &prefix, const QByteArray &headerHash, qint64 number, qint64 count)
    {
        QByteArray position(4, Qt::Uninitialized);
        qToBigEndian(quint32(number), position.data());
        nonce = prefix + position + char(number == count - 1 ? 1 : 0);
        authenticated = headerHash + position;
    }
};

// An empty file also has one frame, so there is always a last frame
qint64 framesFor(qint64 size, qint64 frameSize)
{
    return qMax<qint64>(1, (size + frameSize - 1) / frameSize);
}

template<typename Number>
QByteArray littleEndian(Number number)
{
    QByteArray data(sizeof number, Qt::Uninitialized);
    qToLittleEndian(number, data.data());
    return data;
}

void open(QFile &file, QIODevice::OpenMode mode)
{
    if (!file.open(mode))
        throw Failure{u"%1: %2"_s.arg(QDir::toNativeSeparators(file.fileName()), file.errorString())};
}

void write(QFile &file, const QByteArray &data)
{
    if (file.write(data) != data.size())
        throw Failure{u"%1: %2"_s.arg(QDir::toNativeSeparators(file.fileName()), file.errorString())};
}

QByteArray readExactly(QFile &file, qint64 size)
{
    const QByteArray data = file.read(size);
    if (data.size() != size)
        throw Failure{DAMAGED};
    return data;
}

void checkStop(const std::stop_token &stop)
{
    if (stop.stop_requested())
        throw background::Cancelled{};
}

} // namespace

cloud::Encrypted cloud::encryptFile(const QString &source, const QString &destination, const QByteArray &masterKey,
                                    const std::stop_token &stop, qint64 frameSize)
{
    QFile in(source), out(destination);
    open(in, QIODevice::ReadOnly);
    auto unfinished = qScopeGuard([&] { out.remove(); });
    open(out, QIODevice::WriteOnly | QIODevice::Truncate);

    const qint64 size = in.size(), frames = framesFor(size, frameSize);
    if (frames > MOST_FRAMES)
        throw Failure{u"The backup is too large"_s};
    const QByteArray prefix = randomBytes(PREFIX_SIZE), fileKey = randomBytes(KEY_SIZE),
                     nonce = randomBytes(NONCE_SIZE);
    const QByteArray header = QJsonDocument(QJsonObject{{u"v"_s, VERSION},
                                                        {u"alg"_s, ALGORITHM},
                                                        {u"frame_size"_s, frameSize},
                                                        {u"nonce_prefix"_s, QString::fromLatin1(prefix.toHex())},
                                                        {u"plaintext_size"_s, size},
                                                        {u"frames"_s, frames}})
                                  .toJson(QJsonDocument::Compact);
    const QByteArray headerHash = QCryptographicHash::hash(header, QCryptographicHash::Sha256);

    QCryptographicHash hash(QCryptographicHash::Sha256);
    const auto put = [&](const QByteArray &data) {
        write(out, data);
        hash.addData(data);
    };
    put(QByteArray(MAGIC) + littleEndian(VERSION) + littleEndian(quint16(0)) + littleEndian(quint32(header.size())));
    put(header);
    put(nonce + Key(masterKey).encrypt(fileKey, nonce, headerHash));
    const Key key(fileKey);
    for (qint64 number = 0; number < frames; ++number) {
        checkStop(stop);
        const Frame frame(prefix, headerHash, number, frames);
        const QByteArray data = key.encrypt(readExactly(in, qMin(frameSize, size - number * frameSize)), frame.nonce,
                                            frame.authenticated);
        put(littleEndian(quint32(data.size())));
        put(data);
    }
    if (!out.flush())
        throw Failure{out.errorString()};
    unfinished.dismiss();
    return {out.size(), QString::fromLatin1(hash.result().toHex())};
}

void cloud::decryptFile(const QString &source, const QString &destination, const QByteArray &masterKey,
                        const std::stop_token &stop)
{
    QFile in(source), out(destination);
    open(in, QIODevice::ReadOnly);
    if (in.read(8) != MAGIC)
        throw Failure{u"This is not a backup of YASB Cloud"_s};
    if (const auto version = qFromLittleEndian<quint16>(readExactly(in, 2).constData()); version != VERSION)
        throw Failure{u"This backup needs a newer version of YASB"_s};
    readExactly(in, 2);
    const auto headerSize = qFromLittleEndian<quint32>(readExactly(in, 4).constData());
    if (headerSize > MOST_HEADER)
        throw Failure{DAMAGED};
    const QByteArray header = readExactly(in, headerSize);
    const QByteArray headerHash = QCryptographicHash::hash(header, QCryptographicHash::Sha256);

    const QJsonObject data = QJsonDocument::fromJson(header).object();
    const qint64 frameSize = data[u"frame_size"_s].toInteger(), frames = data[u"frames"_s].toInteger();
    const qint64 size = data[u"plaintext_size"_s].toInteger(-1);
    const QByteArray prefix = QByteArray::fromHex(data[u"nonce_prefix"_s].toString().toLatin1());
    if (data[u"alg"_s].toString() != ALGORITHM || frameSize < 1 || frameSize > MOST_FRAME_SIZE || frames < 1
        || frames > MOST_FRAMES || size < 0 || size > frames * frameSize || frames != framesFor(size, frameSize)
        || prefix.size() != PREFIX_SIZE)
        throw Failure{DAMAGED};

    const QByteArray nonce = readExactly(in, NONCE_SIZE);
    const Key key(Key(masterKey).decrypt(readExactly(in, KEY_SIZE + TAG_SIZE), nonce, headerHash));

    auto unfinished = qScopeGuard([&] { out.remove(); });
    open(out, QIODevice::WriteOnly | QIODevice::Truncate);
    for (qint64 number = 0; number < frames; ++number) {
        checkStop(stop);
        const qint64 length = qFromLittleEndian<quint32>(readExactly(in, 4).constData());
        if (length != qMin(frameSize, size - number * frameSize) + TAG_SIZE)
            throw Failure{DAMAGED};
        const Frame frame(prefix, headerHash, number, frames);
        write(out, key.decrypt(readExactly(in, length), frame.nonce, frame.authenticated));
    }
    if (!in.atEnd())
        throw Failure{DAMAGED};
    if (!out.flush())
        throw Failure{out.errorString()};
    unfinished.dismiss();
}
