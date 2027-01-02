#include "services/quick_launch/ssh_config.h"

#include <QRegularExpression>
#include <QStringList>

namespace {

struct Setting
{
    QString name;
    QString SshHost::*value;
};

const QList<Setting> &settings()
{
    static const QList<Setting> all{{u"HostName"_s, &SshHost::address},
                                    {u"User"_s, &SshHost::user},
                                    {u"Port"_s, &SshHost::port},
                                    {u"IdentityFile"_s, &SshHost::identityFile}};
    return all;
}

struct Line
{
    QString key;
    QString value;

    bool is(const QString &name) const { return key.compare(name, Qt::CaseInsensitive) == 0; }
    // Whether this line starts a new block
    bool startsBlock() const { return is(u"Host"_s) || is(u"Match"_s); }
};

// Parses "Name value" or "Name=value". Returns nothing for comments and empty lines.
Line parse(const QString &line)
{
    static const QRegularExpression setting(uR"(^\s*(\w+)(?:\s*=\s*|\s+)(.+?)\s*$)"_s);
    const auto match = setting.match(line);
    QString value = match.captured(2);
    if (value.size() > 1 && value.startsWith(u'"') && value.endsWith(u'"'))
        value = value.sliced(1, value.size() - 2);
    return {match.captured(1), value};
}

QString lineOf(const Setting &setting, const SshHost &host)
{
    const QString &value = host.*setting.value;
    return u"    %1 %2"_s.arg(setting.name, value.contains(u' ') ? u"\"%1\""_s.arg(value) : value);
}

} // namespace

QList<SshHost> parseSshConfig(const QString &text)
{
    QList<SshHost> hosts;
    bool inHost = false;
    for (const QString &each : text.split(u'\n')) {
        const Line line = parse(each);
        if (line.startsBlock()) {
            inHost = line.is(u"Host"_s) && !line.value.contains(u'*') && !line.value.contains(u'?');
            if (inHost)
                hosts.append({.host = line.value});
            continue;
        }
        const auto setting = std::ranges::find_if(settings(),
                                                  [&](const Setting &setting) { return line.is(setting.name); });
        // If there are several, use the first one
        if (inHost && setting != settings().end() && (hosts.last().*setting->value).isEmpty())
            hosts.last().*setting->value = line.value;
    }
    return hosts;
}

QString addSshHost(const QString &text, const SshHost &host)
{
    const QString end = text.contains(u"\r\n"_s) ? u"\r\n"_s : u"\n"_s;
    QStringList lines{u"Host "_s + host.host};
    for (const Setting &setting : settings()) {
        if (!(host.*setting.value).isEmpty())
            lines.append(lineOf(setting, host));
    }
    const QString before = text.trimmed().isEmpty() ? QString() : text.trimmed() + end + end;
    return before + lines.join(end) + end;
}

QString replaceSshHost(const QString &text, const QString &name, const SshHost &host)
{
    QStringList result;
    // Settings that are missing in the block of the host
    QList<Setting> missing;
    bool inHost = false;
    const auto finish = [&] {
        // Insert before the empty lines at the end of the block
        qsizetype place = result.size();
        while (place > 0 && result[place - 1].trimmed().isEmpty())
            --place;
        for (const Setting &setting : std::as_const(missing)) {
            if (!(host.*setting.value).isEmpty())
                result.insert(place++, lineOf(setting, host) + (text.contains(u"\r\n"_s) ? u"\r"_s : QString()));
        }
        missing.clear();
    };
    for (const QString &each : text.split(u'\n')) {
        const Line line = parse(each);
        const QString end = each.endsWith(u'\r') ? u"\r"_s : QString();
        if (line.startsBlock()) {
            finish();
            inHost = line.is(u"Host"_s) && line.value == name;
            if (inHost)
                missing = settings();
            result.append(inHost ? u"Host "_s + host.host + end : each);
            continue;
        }
        const auto setting = std::ranges::find_if(settings(),
                                                  [&](const Setting &setting) { return line.is(setting.name); });
        if (!inHost || setting == settings().end()) {
            result.append(each);
            continue;
        }
        const bool isFirst = missing.removeIf([&](const Setting &other) { return other.name == setting->name; }) > 0;
        if (!isFirst)
            result.append(each);
        else if (!(host.*setting->value).isEmpty())
            result.append(lineOf(*setting, host) + end);
    }
    finish();
    return result.join(u'\n');
}
