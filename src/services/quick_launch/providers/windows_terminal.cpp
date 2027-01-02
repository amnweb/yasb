#include "services/quick_launch/providers/providers.h"
#include "win/shell/shell.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace {

struct Terminal
{
    QString name;
    QString package;
    QString icon;
};

const QList<Terminal> &terminals()
{
    static const QList<Terminal> all{
        {u"Windows Terminal"_s, u"Microsoft.WindowsTerminal_8wekyb3d8bbwe"_s, u"windows-terminal"_s},
        {u"Windows Terminal Preview"_s, u"Microsoft.WindowsTerminalPreview_8wekyb3d8bbwe"_s,
         u"windows-terminal-preview"_s},
        {u"Windows Terminal Canary"_s, u"Microsoft.WindowsTerminalCanary_8wekyb3d8bbwe"_s,
         u"windows-terminal-canary"_s},
    };
    return all;
}

QString localFile(const QString &path)
{
    const QString file = qEnvironmentVariable("LOCALAPPDATA") + u'/' + path;
    return QFileInfo::exists(file) ? file : QString();
}

QJsonArray profilesOf(const Terminal &terminal)
{
    QFile file(localFile(u"Packages/%1/LocalState/settings.json"_s.arg(terminal.package)));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    // The file can contain comments and a trailing comma
    static const QRegularExpression comments(u"^\\s*//.*$"_s, QRegularExpression::MultilineOption);
    static const QRegularExpression commas(u",(?=\\s*[}\\]])"_s);
    const QString text = QString::fromUtf8(file.readAll()).remove(comments).remove(commas);
    QJsonParseError error;
    const QJsonObject settings = QJsonDocument::fromJson(text.toUtf8(), &error).object();
    if (error.error != QJsonParseError::NoError)
        qWarning().noquote() << "Could not read the settings of" << terminal.name << "-" << error.errorString();
    return settings[u"profiles"][u"list"].toArray();
}

class WindowsTerminal : public Provider
{
public:
    using Provider::Provider;

    bool accepts(const QString &) const override { return false; }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        QList<SearchResult> results;
        int installed = 0;
        for (const Terminal &terminal : terminals()) {
            QString program = localFile(u"Microsoft/WindowsApps/%1/wt.exe"_s.arg(terminal.package));
            if (program.isEmpty())
                continue;
            ++installed;
            QList<SearchResult> profiles;
            for (const QJsonValue &profile : profilesOf(terminal)) {
                const QString name = profile[u"name"].toString(), command = profile[u"commandline"].toString();
                if (name.isEmpty() || profile[u"hidden"].toBool())
                    continue;
                const bool found = std::ranges::any_of(
                    std::array{name, command, terminal.name},
                    [&](const QString &part) { return part.contains(text, Qt::CaseInsensitive); });
                if (!found)
                    continue;
                profiles.append({.title = name,
                                 .description = command,
                                 .icon = quickLaunchIcon(terminal.icon),
                                 .data = {{u"program"_s, program}, {u"profile"_s, profile[u"guid"].toString()}},
                                 .actions = {{u"open"_s, u"Open"_s}, {u"open_admin"_s, u"Open as Administrator"_s}}});
            }
            if (!profiles.isEmpty())
                results << SearchResult{.title = terminal.name, .isSeparator = true} << profiles;
        }
        const QString icon = quickLaunchIcon(u"windows-terminal"_s);
        if (installed == 0) {
            return {{.title = u"No Windows Terminal installation found"_s,
                     .description = u"Install Windows Terminal from the Microsoft Store"_s,
                     .icon = icon}};
        }
        if (results.isEmpty())
            return {
                {.title = u"No matching profiles"_s, .description = u"Try a different search term"_s, .icon = icon}};
        // Only show the name of the installation if there are several
        if (installed == 1)
            results.removeFirst();
        return results;
    }

    Outcome open(const SearchResult &result) override { return runAction(u"open"_s, result); }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        if (!result.data.contains(u"program"_s))
            return Stay;
        const QString program = result.data[u"program"_s].toString(),
                      arguments = u"-p "_s + result.data[u"profile"_s].toString();
        action == u"open_admin" ? win::runAsAdmin(program, arguments) : win::shellOpen(program, arguments);
        return Close;
    }
};

} // namespace

Provider *makeWindowsTerminal(const ProviderSettings &settings)
{
    return new WindowsTerminal(settings);
}
