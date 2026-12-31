#include "support/testing.h"

#include "cloud/encryption.h"
#include "core/files.h"
#include "core/zip_file.h"

#include <QCryptographicHash>
#include <QRandomGenerator>

using testkit::failureOf;

namespace {

QByteArray randomData(qsizetype size)
{
    QByteArray data(size, Qt::Uninitialized);
    QRandomGenerator::global()->generate(data.begin(), data.end());
    return data;
}

} // namespace

class TestEncryption : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        m_key = randomData(32);
    }

    // Backups of users have this format. The key consists of the bytes 0 to 31, and a frame has 64 bytes.
    void aBackupOfTheFirstVersion()
    {
        QByteArray key;
        for (int byte = 0; byte < 32; ++byte)
            key += char(byte);
        cloud::decryptFile(QStringLiteral(TEST_DATA "/old_backup.ysb"), path(u"out.zip"_s), key);
        const auto files = zip::read(files::read(path(u"out.zip"_s)));
        QCOMPARE(files.keys(), (QStringList{u"config.yaml"_s, u"themes/größe 日本.qml"_s}));
        QCOMPARE(files[u"config.yaml"_s], "bars:\n  primary: {}\n");
    }

    void thereAndBack_data()
    {
        QTest::addColumn<int>("size");
        for (const int size : {0, 1, 4095, 4096, 4097, 3 * 4096, 100000})
            QTest::addRow("%d", size) << size;
    }

    void thereAndBack()
    {
        QFETCH(const int, size);
        const QByteArray plain = encrypt(randomData(size));
        const QByteArray encrypted = files::read(path(u"a.ysb"_s));
        QCOMPARE(m_result.size, encrypted.size());
        QCOMPARE(m_result.sha256.toLatin1(), QCryptographicHash::hash(encrypted, QCryptographicHash::Sha256).toHex());
        QVERIFY(size < 100 || !encrypted.contains(plain.first(16)));
        QCOMPARE(decrypt(encrypted), QString());
        QCOMPARE(files::read(path(u"out"_s)), plain);
        // Every backup has a different key
        encrypt(plain);
        QCOMPARE_NE(files::read(path(u"a.ysb"_s)), encrypted);
    }

    void theRealFrameSize()
    {
        const QByteArray plain = randomData(5 * 1024 * 1024 + 12345);
        files::write(path(u"plain"_s), plain);
        cloud::encryptFile(path(u"plain"_s), path(u"a.ysb"_s), m_key);
        QCOMPARE(decrypt(files::read(path(u"a.ysb"_s))), QString());
        QVERIFY(files::read(path(u"out"_s)) == plain);
    }

    void anyChangeIsFound()
    {
        encrypt(randomData(4096 * 3));
        const QByteArray whole = files::read(path(u"a.ysb"_s));
        // The header, the key, the sizes of the frames and the frames
        QList<qsizetype> places{0, 8, 12, 16, 40, 90, 130, 200, whole.size() / 2, whole.size() - 40, whole.size() - 1};
        for (int more = 0; more < 100; ++more)
            places.append(QRandomGenerator::global()->bounded(int(whole.size())));
        for (const qsizetype place : places) {
            // These bytes are reserved for later versions
            if (place == 10 || place == 11)
                continue;
            QByteArray changed = whole;
            changed[place] = char(changed[place] ^ 1);
            QVERIFY2(!decrypt(changed).isEmpty(), qPrintable(QString::number(place)));
            QVERIFY(!QFile::exists(path(u"out"_s)));
        }
        for (const qsizetype size : {whole.size() - 1, whole.size() - 16, whole.size() / 2, qsizetype(200),
                                     qsizetype(20), qsizetype(4), qsizetype(0)})
            QVERIFY2(!decrypt(whole.first(size)).isEmpty(), qPrintable(QString::number(size)));
        QVERIFY(!decrypt(whole + "more").isEmpty());
        QVERIFY(!decrypt("PK\3\4" + QByteArray(64, 0)).isEmpty());
        m_key[0] = char(m_key[0] ^ 1);
        QVERIFY(!decrypt(whole).isEmpty());
        QVERIFY(!QFile::exists(path(u"out"_s)));
    }

    // Detects missing frames, even if the header matches, and swapped frames
    void framesAreInTheirPlace()
    {
        encrypt(randomData(4096 * 3));
        const QByteArray whole = files::read(path(u"a.ysb"_s));
        constexpr qsizetype FRAME = 4 + 4096 + 16;
        const qsizetype start = whole.size() - 3 * FRAME;
        const QByteArray first = whole.sliced(start, FRAME), second = whole.sliced(start + FRAME, FRAME);
        QVERIFY(!decrypt(whole.first(start) + second + first + whole.last(FRAME)).isEmpty());
        QVERIFY(!decrypt(whole.first(start) + first + whole.last(FRAME)).isEmpty());
    }

    void aHeaderThatAsksForTooMuch()
    {
        QVERIFY(!decrypt("YASBSNAP" + QByteArray::fromHex("01000000ffffff7f") + QByteArray(100, 'x')).isEmpty());
        encrypt(randomData(100));
        const QByteArray whole = files::read(path(u"a.ysb"_s));
        QVERIFY(!decrypt(QByteArray(whole).replace("\"frame_size\":4096", "\"frame_size\":-409")).isEmpty());
        QVERIFY(!decrypt(QByteArray(whole).replace("\"frames\":1", "\"frames\":0")).isEmpty());
        // A file from a later version
        QVERIFY(decrypt(QByteArray(whole).replace(8, 1, "\2")).contains(u"newer version"_s));
    }

    void stopping()
    {
        files::write(path(u"plain"_s), randomData(100));
        std::stop_source stop;
        stop.request_stop();
        QVERIFY_THROWS_EXCEPTION(background::Cancelled,
                                 cloud::encryptFile(path(u"plain"_s), path(u"a.ysb"_s), m_key, stop.get_token()));
        QVERIFY(!QFile::exists(path(u"a.ysb"_s)));
    }

private:
    QString path(const QString &name) const { return m_folder->filePath(name); }

    QByteArray encrypt(const QByteArray &plain)
    {
        files::write(path(u"plain"_s), plain);
        m_result = cloud::encryptFile(path(u"plain"_s), path(u"a.ysb"_s), m_key, {}, 4096);
        return plain;
    }

    // Returns the error, or an empty string. The decrypted data is in the file out.
    QString decrypt(const QByteArray &encrypted) const
    {
        files::write(path(u"b.ysb"_s), encrypted);
        return failureOf([&] { cloud::decryptFile(path(u"b.ysb"_s), path(u"out"_s), m_key); });
    }

    std::unique_ptr<QTemporaryDir> m_folder;
    QByteArray m_key;
    cloud::Encrypted m_result;
};

YASB_TEST(TestEncryption)
#include "tst_encryption.moc"
