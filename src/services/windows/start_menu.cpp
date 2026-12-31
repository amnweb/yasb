#include "services/windows/start_menu.h"

#include "services/windows/app_id.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>

namespace {

QString comparable(QString name)
{
    static const QRegularExpression separators(uR"([-_\s]+)"_s);
    return name.replace(separators, u" "_s).trimmed().toLower();
}

} // namespace

StartMenu::StartMenu()
{
    for (const char *variable : {"APPDATA", "PROGRAMDATA"}) {
        const QString root = qEnvironmentVariable(variable);
        if (root.isEmpty())
            continue;
        QDirIterator files(root + u"/Microsoft/Windows/Start Menu/Programs"_s, {u"*.lnk"_s}, QDir::Files,
                           QDirIterator::Subdirectories);
        while (files.hasNext()) {
            const QFileInfo file = files.nextFileInfo();
            const QString path = QDir::toNativeSeparators(file.absoluteFilePath());
            if (const auto shortcut = win::readShortcut(path))
                m_entries.append({path, file.completeBaseName(), *shortcut});
        }
    }
}

const StartMenu::Entry *StartMenu::withAppId(const QString &id) const
{
    const auto found = std::ranges::find_if(m_entries, [&](const Entry &entry) { return entry.shortcut.appId == id; });
    return id.isEmpty() || found == m_entries.end() ? nullptr : &*found;
}

const StartMenu::Entry *StartMenu::ofProgram(const QString &program, const QStringList &names) const
{
    const QStringList paths = programPaths(program);
    const QString programName = QFileInfo(program).completeBaseName();
    const Entry *best = nullptr;
    qsizetype bestScore = -1;
    for (const Entry &entry : m_entries) {
        if (entry.shortcut.target.isEmpty()
            || (!paths.contains(programPaths(entry.shortcut.target).constFirst())
                && entry.name.compare(programName, Qt::CaseInsensitive) != 0))
            continue;
        qsizetype score = 0;
        for (qsizetype index = 0; index < names.size(); ++index) {
            if (entry.name.compare(names[index], Qt::CaseInsensitive) == 0)
                score = std::max(score, 100 - index * 10);
            else if (entry.name.contains(names[index], Qt::CaseInsensitive))
                score = std::max(score, 70 - index * 10);
        }
        if (score > bestScore) {
            best = &entry;
            bestScore = score;
        }
    }
    return best;
}

const StartMenu::Entry *StartMenu::named(const QStringList &names) const
{
    QStringList wanted;
    for (const QString &name : names)
        wanted.append(comparable(name));
    const auto found = std::ranges::find_if(
        m_entries, [&](const Entry &entry) { return wanted.contains(comparable(entry.name)); });
    return found != m_entries.end() ? &*found : nullptr;
}
