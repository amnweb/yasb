#include "services/quick_launch/providers/providers.h"
#include "win/network/ports.h"
#include "win/system/process.h"

namespace {

const QString EXAMPLES = u"e.g. pv 80, pv tcp 443, pv chrome, pv kill 80"_s;

// The syntax is [kill] [tcp | udp] [port or process ID] [name]
struct Filter
{
    bool kill = false;
    QString protocol;
    // A part of the port, or the complete port for kill. It can also be a process ID.
    QString number;
    QString name;

    static Filter parse(const QString &text)
    {
        QStringList words = text.toLower().split(u' ', Qt::SkipEmptyParts);
        Filter filter;
        const auto next = [&words](const QStringList &wanted) {
            return !words.isEmpty() && wanted.contains(words.first());
        };
        if (next({u"kill"_s, u"k"_s})) {
            filter.kill = true;
            words.removeFirst();
        }
        if (next({u"tcp"_s, u"udp"_s, u"all"_s})) {
            filter.protocol = words.takeFirst();
            if (filter.protocol == u"all")
                filter.protocol.clear();
        }
        if (!words.isEmpty() && std::ranges::all_of(words.first(), [](QChar letter) { return letter.isDigit(); }))
            filter.number = words.takeFirst();
        filter.name = words.join(u' ');
        return filter;
    }

    bool matches(const win::Port &port, const QString &process) const
    {
        if (!protocol.isEmpty() && (protocol == u"tcp") != port.isTcp)
            return false;
        if (kill && !number.isEmpty()) {
            const uint value = number.toUInt();
            const bool found = value > 65535 ? port.process == value
                                             : port.localPort == value || (port.isTcp && port.remotePort == value);
            if (!found)
                return false;
        } else if (!QString::number(port.localPort).contains(number)) {
            return false;
        }
        const QStringList parts{process, port.local, port.remote, port.isTcp ? u"tcp"_s : u"udp"_s, port.state};
        return name.isEmpty() || parts.join(u' ').contains(name, Qt::CaseInsensitive);
    }
};

class PortViewer : public Provider
{
public:
    using Provider::Provider;

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        if (text.isEmpty())
            return {hint(u"Port Viewer"_s, EXAMPLES)};
        const Filter filter = Filter::parse(text);
        QHash<DWORD, QString> programs;
        for (const win::RunningProcess &process : win::runningProcesses())
            programs.insert(process.id, process.program);
        // There are many connections, so they are only shown if the user searches for them
        const bool all = filter.kill || !filter.name.isEmpty() || option(u"include_established"_s, false)
                         || !option(u"tcp_listening_only"_s, true);
        QList<SearchResult> results;
        for (const win::Port &port : win::openPorts()) {
            const QString program = programs.value(port.process);
            const QString name = program.isEmpty() ? u"PID %1"_s.arg(port.process) : program;
            if (port.isTcp && !all && port.state != u"LISTENING")
                continue;
            if (filter.matches(port, name) && results.size() < maxResults())
                results.append(filter.kill ? killRow(port, name) : row(port, program));
        }
        if (results.isEmpty())
            return {hint(u"No matching ports"_s, EXAMPLES)};
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        if (result.data.contains(u"text"_s)) {
            copy(result.data[u"text"_s].toString());
            return Stay;
        }
        if (!result.data.contains(u"process"_s))
            return Stay;
        const DWORD process = result.data[u"process"_s].toUInt();
        if (!win::endProcess(process))
            qWarning().noquote() << "Could not end the process" << process << "-" << win::errorText();
        return Refresh;
    }

private:
    static SearchResult hint(const QString &title, const QString &description)
    {
        return {.title = title, .description = description, .icon = quickLaunchIcon(u"port"_s)};
    }

    static SearchResult withIcon(SearchResult result, const win::Port &port)
    {
        if (port.process != 0)
            result.iconSource = IconSource::process(port.process);
        return result;
    }

    static SearchResult killRow(const win::Port &port, const QString &name)
    {
        QStringList parts{protocol(port), port.local, port.state, u"PID %1"_s.arg(port.process)};
        parts.removeAll(QString());
        SearchResult result = hint(u"Kill "_s + name, parts.join(u", "_s));
        result.data[u"process"_s] = uint(port.process);
        return withIcon(result, port);
    }

    static SearchResult row(const win::Port &port, const QString &program)
    {
        QStringList parts{port.state, u"PID %1"_s.arg(port.process),
                          port.remotePort == 0 ? QString() : u"-> "_s + port.remote};
        parts.removeAll(QString());
        const QString title = protocol(port) + u' ' + port.local;
        SearchResult result = hint(program.isEmpty() ? title : title + u"  (%1)"_s.arg(program), parts.join(u", "_s));
        result.data[u"text"_s] =
            u"%1 %2 PID %3 %4"_s.arg(title, port.state).arg(port.process).arg(program).simplified();
        return withIcon(result, port);
    }

    static QString protocol(const win::Port &port) { return port.isTcp ? u"TCP"_s : u"UDP"_s; }
};

} // namespace

Provider *makePortViewer(const ProviderSettings &settings)
{
    return new PortViewer(settings);
}
