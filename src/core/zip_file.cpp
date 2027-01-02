#include "core/zip_file.h"

#include "core/background.h"
#include "core/files.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QScopeGuard>

#include <miniz.h>

namespace {

// More than any addon needs
constexpr quint64 MOST_BYTES = 1024 * 1024 * 1024;

[[noreturn]] void fail(mz_zip_archive &archive)
{
    const mz_zip_error error = mz_zip_get_last_error(&archive);
    const QLatin1StringView reason(mz_zip_get_error_string(error));
    throw background::Failure{u"the ZIP file can't be used: %1"_s.arg(reason)};
}

size_t readAt(void *device, mz_uint64 offset, void *data, size_t size)
{
    auto *file = static_cast<QIODevice *>(device);
    return file->seek(qint64(offset)) ? size_t(qMax<qint64>(0, file->read(static_cast<char *>(data), qint64(size))))
                                      : 0;
}

size_t writeAt(void *device, mz_uint64 offset, const void *data, size_t size)
{
    auto *file = static_cast<QIODevice *>(device);
    return file->seek(qint64(offset))
               ? size_t(qMax<qint64>(0, file->write(static_cast<const char *>(data), qint64(size))))
               : 0;
}

// A file for a new archive. Its data is read when it is written to the archive.
struct Entry
{
    QString path;
    std::function<QByteArray()> data;
    QDateTime changed;
};

void write(QIODevice &device, const QList<Entry> &entries)
{
    mz_zip_archive archive{};
    archive.m_pWrite = writeAt;
    archive.m_pIO_opaque = &device;
    if (!mz_zip_writer_init(&archive, 0))
        fail(archive);
    const auto end = qScopeGuard([&] { mz_zip_writer_end(&archive); });
    for (const Entry &entry : entries) {
        const QByteArray path = entry.path.toUtf8(), data = entry.data();
        // ZIP files can't store dates before 1980
        time_t changed = qMax(entry.changed, QDate(1980, 1, 2).startOfDay()).toSecsSinceEpoch();
        if (!mz_zip_writer_add_mem_ex_v2(&archive, path.constData(), data.constData(), size_t(data.size()), nullptr, 0,
                                         MZ_DEFAULT_LEVEL, 0, 0, &changed, nullptr, 0, nullptr, 0))
            fail(archive);
    }
    if (!mz_zip_writer_finalize_archive(&archive))
        fail(archive);
}

class Reader
{
public:
    explicit Reader(QIODevice &device)
    {
        m_archive.m_pRead = readAt;
        m_archive.m_pIO_opaque = &device;
        if (!mz_zip_reader_init(&m_archive, mz_uint64(device.size()), 0))
            fail(m_archive);
    }
    ~Reader() { mz_zip_reader_end(&m_archive); }
    Q_DISABLE_COPY_MOVE(Reader)

    mz_uint count() { return mz_zip_reader_get_num_files(&m_archive); }

    mz_zip_archive_file_stat stat(mz_uint index)
    {
        mz_zip_archive_file_stat stat;
        if (!mz_zip_reader_file_stat(&m_archive, index, &stat))
            fail(m_archive);
        return stat;
    }

    // Reads a file and verifies its CRC-32 checksum
    QByteArray data(mz_uint index, quint64 size)
    {
        QByteArray data(qsizetype(size), Qt::Uninitialized);
        if (!mz_zip_reader_extract_to_mem(&m_archive, index, data.data(), size_t(size), 0))
            fail(m_archive);
        return data;
    }

private:
    mz_zip_archive m_archive{};
};

// Throws if a file with this path can't be created by Windows, or would end up in another folder or under a different
// name
void checkName(const QString &path)
{
    static const QRegularExpression device(uR"(^(CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|COM[1-9]|LPT[1-9])(\.|$))"_s,
                                           QRegularExpression::CaseInsensitiveOption);
    // Windows treats \ as a separator, and : is used for drives and alternate data streams
    static const QRegularExpression never(uR"([\\:\x00-\x1f\x7f])"_s);
    bool allowed = !path.contains(never);
    for (const QString &part : path.split(u'/')) {
        // This also excludes "." and "..", because Windows removes dots and spaces at the end of names
        allowed = allowed && !part.isEmpty() && !part.endsWith(u'.') && !part.endsWith(u' ') && !part.contains(device);
    }
    if (!allowed)
        throw background::Failure{u"the ZIP file has a file that isn't allowed: %1"_s.arg(path)};
}

void checkStop(const std::stop_token &stop)
{
    if (stop.stop_requested())
        throw background::Cancelled{};
}

} // namespace

zip::Files zip::read(const QByteArray &archive)
{
    QBuffer buffer;
    buffer.setData(archive);
    buffer.open(QIODevice::ReadOnly);
    Reader reader(buffer);
    quint64 total = 0;
    Files files;
    for (mz_uint index = 0; index < reader.count(); ++index) {
        const mz_zip_archive_file_stat stat = reader.stat(index);
        if (stat.m_is_directory)
            continue;
        const QString path = QString::fromUtf8(stat.m_filename);
        checkName(path);
        // Check the size before unpacking, because a small archive can contain gigabytes of data
        total += stat.m_uncomp_size;
        if (stat.m_uncomp_size > MOST_BYTES || total > MOST_BYTES)
            throw background::Failure{u"the ZIP file is too large"_s};
        files.insert(path, reader.data(index, stat.m_uncomp_size));
    }
    return files;
}

QByteArray zip::make(const Files &files)
{
    QList<Entry> entries;
    for (auto file = files.begin(); file != files.end(); ++file)
        entries.append({file.key(), [data = file.value()] { return data; }, QDateTime::currentDateTime()});
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    write(buffer, entries);
    return buffer.data();
}

void zip::pack(const QList<Source> &sources, const QString &archive, const std::stop_token &stop)
{
    QList<Entry> entries;
    for (const Source &source : sources) {
        entries.append({source.name,
                        [path = source.path, stop] {
                            checkStop(stop);
                            return files::read(path);
                        },
                        QFileInfo(source.path).lastModified()});
    }
    QFile file(archive);
    auto unfinished = qScopeGuard([&] { file.remove(); });
    if (!file.open(QIODevice::ReadWrite | QIODevice::Truncate))
        throw background::Failure{u"%1 can't be written: %2"_s.arg(archive, file.errorString())};
    write(file, entries);
    if (!file.flush())
        throw background::Failure{u"%1 can't be written: %2"_s.arg(archive, file.errorString())};
    // Verify the archive, because the caller may replace the original files next
    Reader reader(file);
    bool complete = reader.count() == mz_uint(entries.size());
    for (mz_uint index = 0; complete && index < reader.count(); ++index) {
        const mz_zip_archive_file_stat stat = reader.stat(index);
        complete = QString::fromUtf8(stat.m_filename) == entries[index].path
                   && reader.data(index, stat.m_uncomp_size) == entries[index].data();
    }
    if (!complete)
        throw background::Failure{u"%1 could not be saved whole"_s.arg(archive)};
    unfinished.dismiss();
}

void zip::unpack(const QString &archive, const QString &folder, const std::stop_token &stop)
{
    QFile file(archive);
    if (!file.open(QIODevice::ReadOnly))
        throw background::Failure{u"%1 can't be read: %2"_s.arg(archive, file.errorString())};
    Reader reader(file);
    // Check all files before the first one is written
    for (const bool isCheck : {true, false}) {
        for (mz_uint index = 0; index < reader.count(); ++index) {
            const mz_zip_archive_file_stat stat = reader.stat(index);
            if (stat.m_is_directory)
                continue;
            checkStop(stop);
            const QString path = QString::fromUtf8(stat.m_filename);
            checkName(path);
            const QByteArray data = reader.data(index, stat.m_uncomp_size);
            if (!isCheck)
                files::write(folder + u'/' + path, data);
        }
    }
}
