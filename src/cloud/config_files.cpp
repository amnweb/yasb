#include "cloud/config_files.h"

#include "core/background.h"
#include "core/paths.h"

#include <QDebug>
#include <QDir>
#include <QRegularExpression>

#include <filesystem>

namespace fs = std::filesystem;

namespace {

const QStringList SKIPPED_FILES{u"*.log"_s, u"*.log.*"_s, u"*.tmp"_s, u"*.temp"_s, u"*.bak"_s, u"~$*"_s};
// dumps contains the crash dumps enabled with yasbc
const QStringList SKIPPED_FOLDERS{u"__pycache__"_s,  u".git"_s,        u".venv"_s, u"venv"_s,
                                  u"node_modules"_s, u".mypy_cache"_s, u"dumps"_s};

class Rules
{
public:
    explicit Rules(const QStringList &rules)
    {
        for (const QString &rule : rules) {
            QRegularExpression pattern(
                QRegularExpression::wildcardToRegularExpression(rule, QRegularExpression::NonPathWildcardConversion),
                QRegularExpression::CaseInsensitiveOption);
            // For example a [ without a closing ]
            if (!pattern.isValid())
                pattern.setPattern(QRegularExpression::anchoredPattern(QRegularExpression::escape(rule)));
            (rule.contains(u'/') ? m_paths : m_names).append(pattern);
        }
    }

    bool match(const QString &path) const
    {
        const auto matches = [](const QList<QRegularExpression> &rules, const QString &text) {
            return std::ranges::any_of(rules, [&](const auto &rule) { return rule.match(text).hasMatch(); });
        };
        return matches(m_names, path.section(u'/', -1)) || matches(m_paths, path);
    }

private:
    QList<QRegularExpression> m_names;
    QList<QRegularExpression> m_paths;
};

qint64 nanoseconds(fs::file_time_type time)
{
    // Windows file times are in units of 100 ns since 1601
    constexpr qint64 YEAR_1970 = 116444736000000000;
    return (time.time_since_epoch().count() - YEAR_1970) * 100;
}

} // namespace

QList<cloud::ConfigFile> cloud::configFiles(const QStringList &userRules)
{
    const QString root = paths::configDir(), config = QFileInfo(paths::configFile()).fileName();
    if (!QFileInfo(root).isDir())
        throw background::Failure{u"There is no config folder at %1"_s.arg(QDir::toNativeSeparators(root))};
    const Rules rules(SKIPPED_FILES + userRules);
    QList<ConfigFile> files;
    // The folders that still have to be read. Each path ends with a slash.
    QStringList folders{QString()};
    while (!folders.isEmpty()) {
        const QString folder = folders.takeFirst();
        std::error_code error;
        for (fs::directory_iterator entry(QDir::toNativeSeparators(root + u'/' + folder).toStdWString(), error), end;
             !error && entry != end; entry.increment(error)) {
            const QString name = QString::fromStdWString(entry->path().filename().wstring());
            // Symbolic links and junctions have other file types, so they are skipped
            const fs::file_type type = entry->symlink_status(error).type();
            if (type == fs::file_type::directory) {
                if (!SKIPPED_FOLDERS.contains(name, Qt::CaseInsensitive))
                    folders.append(folder + name + u'/');
            } else if (type == fs::file_type::regular && (folder + name == config || !rules.match(folder + name))) {
                files.append({folder + name, root + u'/' + folder + name, qint64(entry->file_size(error)),
                              nanoseconds(entry->last_write_time(error))});
            }
        }
        // Stop here, because an incomplete backup would look like a complete one
        if (error) {
            throw background::Failure{u"%1 can't be read: %2"_s.arg(QDir::toNativeSeparators(root + u'/' + folder),
                                                                    win::errorText(DWORD(error.value())))};
        }
    }
    std::ranges::sort(files, {}, &ConfigFile::name);
    return files;
}

qint64 cloud::sizeOf(const QList<ConfigFile> &files)
{
    qint64 size = 0;
    for (const ConfigFile &file : files)
        size += file.size;
    return size;
}
