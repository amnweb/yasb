#include "services/quick_launch/providers/providers.h"
#include "win/system/process.h"

namespace {

const QString COMMAND = u"kill "_s;

// Without these processes Windows would crash, or it would start them again
bool isProtected(const QString &program)
{
    static const QSet<QString> programs{
        u"[system process]"_s, u"system"_s,    u"registry"_s, u"smss.exe"_s,     u"csrss.exe"_s,    u"wininit.exe"_s,
        u"services.exe"_s,     u"lsass.exe"_s, u"dwm.exe"_s,  u"explorer.exe"_s, u"winlogon.exe"_s, u"svchost.exe"_s,
    };
    return programs.contains(program.toLower());
}

class KillProcess : public Provider
{
public:
    using Provider::Provider;

    bool accepts(const QString &text) const override
    {
        return text.size() > COMMAND.size() && text.startsWith(COMMAND, Qt::CaseInsensitive);
    }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        const QString name = text.startsWith(COMMAND, Qt::CaseInsensitive) ? text.sliced(COMMAND.size()).trimmed()
                                                                           : text;
        const QString icon = quickLaunchIcon(u"kill-process"_s);
        if (name.isEmpty())
            return {{.title = u"Type a process name to kill"_s,
                     .description = u"e.g. notepad, chrome, firefox"_s,
                     .icon = icon}};
        struct Group
        {
            QString program;
            QVariantList ids;
            quint64 memory = 0;
        };
        QList<Group> groups;
        for (const win::RunningProcess &process : win::runningProcesses()) {
            if (!process.program.contains(name, Qt::CaseInsensitive) || isProtected(process.program))
                continue;
            auto group = std::ranges::find_if(groups, [&](const Group &known) {
                return known.program.compare(process.program, Qt::CaseInsensitive) == 0;
            });
            if (group == groups.end())
                group = groups.insert(groups.end(), {process.program, {}, 0});
            group->ids.append(uint(process.id));
            group->memory += win::processMemory(process.id);
        }
        std::ranges::stable_sort(groups, std::greater(), &Group::memory);
        QList<SearchResult> results;
        for (const Group &group : std::as_const(groups)) {
            const auto count = group.ids.size();
            results.append({.title = u"Kill "_s + group.program,
                            .description = u"%1 %2, %3 MB"_s.arg(count)
                                               .arg(count == 1 ? u"process"_s : u"processes"_s)
                                               .arg(double(group.memory) / (1024 * 1024), 0, 'f', 1),
                            .icon = icon,
                            .data = {{u"program"_s, group.program}, {u"ids"_s, group.ids}}});
        }
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        const QString program = result.data[u"program"_s].toString();
        int ended = 0;
        for (const QVariant &id : result.data[u"ids"_s].toList()) {
            // The process may have ended in the meantime, and Windows reuses process IDs
            if (win::processPath(id.toUInt()).endsWith(u'\\' + program, Qt::CaseInsensitive)
                && win::endProcess(id.toUInt()))
                ++ended;
            else
                qWarning().noquote() << "Could not end" << program << "with the process id" << id.toUInt();
        }
        if (ended > 0)
            qInfo().noquote() << u"Ended %1 of %2"_s.arg(ended).arg(program);
        return ended > 0 ? Close : Refresh;
    }
};

} // namespace

Provider *makeKillProcess(const ProviderSettings &settings)
{
    return new KillProcess(settings);
}
