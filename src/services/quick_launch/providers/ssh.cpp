#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/ssh_config.h"
#include "services/quick_launch/terminal.h"
#include "win/shell/shell.h"

#include <QDir>

namespace {

const QString ICON = u"ssh"_s;

class Ssh : public Provider
{
public:
    explicit Ssh(const ProviderSettings &settings)
        : Provider(settings)
        , m_custom(option(u"ssh_config_path"_s, QString()))
        , m_file(m_custom.isEmpty() ? QDir::homePath() + u"/.ssh/config"_s : win::expandEnvironment(m_custom))
    {
    }

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        const QList<SshHost> hosts = parseSshConfig(readFile());
        QList<SearchResult> results;
        for (const SshHost &host : hosts) {
            const bool found = std::ranges::any_of(
                std::array{host.host, host.address, host.user},
                [&](const QString &part) { return part.contains(text, Qt::CaseInsensitive); });
            if (found)
                results.append(row(host));
        }
        if (hosts.isEmpty())
            results.append(hint(u"No SSH hosts found"_s, u"Add Host entries to ~/.ssh/config to see them here"_s));
        else if (results.isEmpty())
            return {hint(u"No matching SSH hosts"_s, u"Try a different search term"_s)};
        if (text.isEmpty() || hosts.isEmpty()) {
            SearchResult create = hint(u"Add new connection"_s, u"Create a new SSH host entry"_s);
            create.preview = form({});
            results.append(create);
        }
        return results;
    }

    Outcome open(const SearchResult &result) override
    {
        if (!result.data.contains(u"host"_s))
            return Stay;
        connectTo(result.data[u"host"_s].toString(), false);
        return Close;
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        const QString host = result.data[u"host"_s].toString();
        if (action == u"copy_cmd") {
            copy(result.data[u"command"_s].toString());
            return Stay;
        }
        if (action == u"edit") {
            m_edited = host;
            return Refresh;
        }
        connectTo(host, action == u"open_admin");
        return Close;
    }

    Outcome submit(const QString &action, const SearchResult &result, const QVariantMap &values) override
    {
        const auto value = [&values](const QString &id) { return values[id].toString().trimmed(); };
        const SshHost host{value(u"host"_s), value(u"hostname"_s), value(u"user"_s), value(u"port"_s),
                           value(u"identityfile"_s)};
        if (action == u"save_ssh_connection") {
            if (host.host.isEmpty() || host.host.contains(u'*'))
                return Stay;
            const QString before = readFile(), edited = result.data.value(u"host"_s).toString();
            writeFile(edited.isEmpty() ? addSshHost(before, host) : replaceSshHost(before, edited, host));
        }
        m_edited.clear();
        return Refresh;
    }

    void cancelEdit() override { m_edited.clear(); }
    void popupClosed() override { m_edited.clear(); }

private:
    static SearchResult hint(const QString &title, const QString &description)
    {
        return {.title = title, .description = description, .icon = quickLaunchIcon(ICON)};
    }

    static Preview form(const SshHost &host)
    {
        const auto field = [](const QString &id, const QString &label, const QString &placeholder,
                              const QString &value) {
            return Preview::Field{id, u"text"_s, label, placeholder, value};
        };
        return {.kind = Preview::Edit,
                .fields = {field(u"host"_s, u"Host alias"_s, u"e.g. myserver"_s, host.host),
                           field(u"hostname"_s, u"Hostname / IP"_s, u"e.g. 192.168.1.10"_s, host.address),
                           field(u"user"_s, u"User"_s, u"e.g. root"_s, host.user),
                           field(u"port"_s, u"Port"_s, u"22"_s, host.port),
                           field(u"identityfile"_s, u"Identity file"_s,
                                 u"e.g. ~/.ssh/id_rsa  (leave blank for default)"_s, host.identityFile)},
                .action = u"save_ssh_connection"_s};
    }

    // The command contains all settings of the host, so it also works on another PC
    static QString commandFor(const SshHost &host)
    {
        QStringList arguments{u"ssh"_s};
        if (!host.port.isEmpty())
            arguments << u"-p"_s << host.port;
        if (!host.identityFile.isEmpty())
            arguments << u"-i"_s << host.identityFile;
        const QString address = host.address.isEmpty() ? host.host : host.address;
        arguments << (host.user.isEmpty() ? address : host.user + u'@' + address);
        return win::joinArguments(arguments);
    }

    SearchResult row(const SshHost &host) const
    {
        QStringList parts;
        if (!host.address.isEmpty() && host.address != host.host)
            parts.append(host.address);
        if (!host.user.isEmpty())
            parts.append(u"user: "_s + host.user);
        if (!host.port.isEmpty())
            parts.append(u"port: "_s + host.port);
        const QString command = commandFor(host);
        SearchResult result = hint(host.host, parts.isEmpty() ? command : parts.join(u" · "_s));
        result.data = {{u"host"_s, host.host}, {u"command"_s, command}};
        result.actions = {{u"open"_s, u"Open"_s},
                          {u"open_admin"_s, u"Open as Administrator"_s},
                          {u"copy_cmd"_s, u"Copy SSH Command"_s},
                          {.id = u"edit"_s, .label = u"Edit connection"_s, .separatorBefore = true}};
        if (host.host == m_edited)
            result.preview = form(host);
        return result;
    }

    // Use the name of the host, so that ssh applies all settings from the config file
    void connectTo(const QString &host, bool asAdmin) const
    {
        QStringList arguments{u"ssh"_s};
        if (!m_custom.isEmpty())
            arguments << u"-F"_s << m_file;
        arguments << host.section(u' ', 0, 0);
        runInTerminal(arguments, u"SSH: "_s + host, asAdmin);
    }

    QString readFile() const
    {
        QFile file(m_file);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

    void writeFile(const QString &text) const
    {
        QDir().mkpath(QFileInfo(m_file).path());
        // Overwrite the existing file, because ssh requires its permissions to stay the same
        QFile file(m_file);
        if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0)
            qWarning().noquote() << "Could not write" << m_file << "-" << file.errorString();
    }

    const QString m_custom;
    const QString m_file;
    // The host that is being edited
    QString m_edited;
};

} // namespace

Provider *makeSsh(const ProviderSettings &settings)
{
    return new Ssh(settings);
}
