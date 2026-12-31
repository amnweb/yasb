#include "cli/table.h"

namespace cli {

namespace {

const Option HELP = {{u"-h"_s, u"--help"_s}, u"Print help"_s};
const Option SILENT = {{u"-s"_s, u"--silent"_s}, u"Silence print messages"_s};
const Option SCREEN = {{u"-s"_s, u"--screen"_s}, u"Screen name (optional)"_s, u"SCREEN"_s};
const Option YES = {{u"-y"_s, u"--yes"_s}, u"Skip the confirmation"_s};

const Argument BACKUP = {.name = u"backup"_s, .help = u"Backup id from `yasbc cloud list`, or `latest`"_s};

const Command HELP_COMMAND = {
    .name = u"help"_s,
    .help = u"Print this message or the help of the given command"_s,
    .arguments = {{.name = u"command"_s, .optional = true, .many = true}},
};

QList<Option> optionsOf(const Command &command)
{
    return command.options + QList{HELP};
}

QString placeholder(const Argument &argument)
{
    const QString name = argument.name.toUpper();
    if (argument.many)
        return u"[%1]..."_s.arg(name);
    return argument.optional ? u"[%1]"_s.arg(name) : u"<%1>"_s.arg(name);
}

} // namespace

const Command &root()
{
    static const Command command = {
        .name = u"yasbc"_s,
        .help = u"The command-line interface for YASB Reborn"_s,
        .options = {{{u"-v"_s, u"--version"_s}, u"Print version"_s},
                    {{u"-c"_s, u"--config"_s}, u"Print config directory path"_s}},
        .commands =
            {
                {.name = u"start"_s, .help = u"Start the application"_s, .options = {SILENT}},
                {.name = u"stop"_s,
                 .help = u"Stop the application"_s,
                 .options = {SILENT, {{u"-f"_s, u"--force"_s}, u"Force stop the application"_s}}},
                {.name = u"reload"_s, .help = u"Reload the application"_s, .options = {SILENT}},
                {.name = u"enable-autostart"_s,
                 .help = u"Enable autostart on system boot"_s,
                 .options = {{{u"--task"_s}, u"Enable autostart as a scheduled task"_s}}},
                {.name = u"disable-autostart"_s,
                 .help = u"Disable autostart on system boot"_s,
                 .options = {{{u"--task"_s}, u"Disable autostart as a scheduled task"_s}}},
                {.name = u"enable-crash-dumps"_s, .help = u"Enable crash dumps for troubleshooting"_s},
                {.name = u"disable-crash-dumps"_s, .help = u"Disable crash dumps"_s},
                {.name = u"monitor-information"_s, .help = u"Show information about connected monitors"_s},
                {.name = u"check-desktops"_s,
                 .help = u"Check whether virtual desktops work with this version of Windows, for a bug report"_s,
                 .options = {{{u"-f"_s, u"--full"_s},
                              u"Also make a desktop, switch to it and back, and delete it again"_s}}},
                {.name = u"show-bar"_s, .help = u"Show the bar on all or a specific screen"_s, .options = {SCREEN}},
                {.name = u"hide-bar"_s, .help = u"Hide the bar on all or a specific screen"_s, .options = {SCREEN}},
                {.name = u"toggle-bar"_s, .help = u"Toggle the bar on all or a specific screen"_s, .options = {SCREEN}},
                {.name = u"set-channel"_s,
                 .help = u"Switch release channels"_s,
                 .arguments =
                     {{.name = u"target_channel"_s,
                       .help =
                           u"'stable' for tested releases, 'preview' for the latest updates or 'dev' for early test builds"_s,
                       .choices = {u"stable"_s, u"preview"_s, u"dev"_s}}}},
                {.name = u"update"_s, .help = u"Update the application"_s},
                {.name = u"log"_s, .help = u"Tail yasb process logs (cancel with Ctrl-C)"_s},
                {.name = u"reset"_s, .help = u"Restore default config files and clear cache"_s},
                {.name = u"cloud"_s,
                 .help = u"Back up and restore your config with YASB Cloud"_s,
                 .commands =
                     {
                         {.name = u"auth"_s, .help = u"Sign in through your browser"_s},
                         {.name = u"logout"_s, .help = u"Sign out on this machine"_s},
                         {.name = u"status"_s, .help = u"Show the signed-in account, plan and usage"_s},
                         {.name = u"list"_s,
                          .help = u"List your backups"_s,
                          .options = {{{u"-s"_s, u"--search"_s},
                                       u"Only backups whose note or PC name contains this"_s,
                                       u"SEARCH"_s},
                                      {{u"-p"_s, u"--page"_s}, u"Which page to show, 50 per page"_s, u"PAGE"_s}}},
                         {.name = u"backup"_s,
                          .help = u"Back up the configuration directory now"_s,
                          .options = {{{u"-n"_s, u"--note"_s}, u"Label for this backup"_s, u"NOTE"_s}}},
                         {.name = u"restore"_s,
                          .help = u"Replace the configuration with a backup"_s,
                          .arguments = {BACKUP},
                          .options = {YES}},
                         {.name = u"save"_s,
                          .help = u"Save a backup to a folder without restoring it"_s,
                          .arguments = {BACKUP, {.name = u"folder"_s, .help = u"Where to write it"_s}}},
                         {.name = u"delete"_s,
                          .help = u"Delete a backup from YASB Cloud"_s,
                          .arguments = {BACKUP},
                          .options = {YES}},
                         {.name = u"share"_s, .help = u"Publish a backup and print its link"_s, .arguments = {BACKUP}},
                         {.name = u"unshare"_s, .help = u"Stop sharing a backup"_s, .arguments = {BACKUP}},
                         HELP_COMMAND,
                     }},
                {.name = u"addons"_s,
                 .help = u"Search, install, update and list widgets, themes, layouts and configs"_s,
                 .commands =
                     {
                         {.name = u"search"_s,
                          .help = u"Search YASB's widgets and the addons repository"_s,
                          .arguments = {{.name = u"text"_s,
                                         .help = u"Look for this in the name, id, description, author or type"_s}}},
                         {.name = u"show"_s,
                          .help = u"Show everything about one of YASB's widgets or an addon"_s,
                          .arguments =
                              {{.name = u"id"_s,
                                .help = u"The addon, such as amnweb.clock, or YASB's widget, such as clock"_s}},
                          .options = {{{u"--versions"_s}, u"Show only the versions you can install"_s}}},
                         {.name = u"install"_s,
                          .help = u"Install an addon, or YASB's own widget to change its settings"_s,
                          .arguments =
                              {{.name = u"id"_s,
                                .help =
                                    u"The addon, such as amnweb.clock, its GitHub link, or YASB's widget, such as clock"_s}},
                          .options = {{{u"--version"_s}, u"Install this version, not the newest"_s, u"VERSION"_s},
                                      {{u"--full"_s}, u"Install YASB's whole widget, not only its settings"_s},
                                      {{u"--force"_s}, u"Replace it if you have it"_s}}},
                         {.name = u"update"_s,
                          .help = u"List updates for your copies of YASB's widgets and your addons, or update them"_s,
                          .arguments =
                              {{.name = u"id"_s, .help = u"Update this widget, theme or layout"_s, .optional = true}},
                          .options = {{{u"--all"_s}, u"Update all of them"_s}}},
                         {.name = u"list"_s, .help = u"List your addons and copies of YASB's widgets"_s},
                         HELP_COMMAND,
                     }},
                {.name = u"config-dir"_s, .help = u"Open config directory in file explorer"_s},
                {.name = u"write-qml-ini"_s, .help = u"Write .qmlls.ini and .qmllint.ini to the config directory"_s},
                HELP_COMMAND,
            },
    };
    return command;
}

const Command *find(const Command &root, const QStringList &path)
{
    const Command *command = &root;
    for (const QString &name : path) {
        const auto found = std::ranges::find(command->commands, name, &Command::name);
        if (found == command->commands.end())
            return nullptr;
        command = &*found;
    }
    return command;
}

Parsed parse(const Command &root, const QStringList &arguments)
{
    Parsed parsed;
    const Command *command = &root;
    QStringList positional;
    bool onlyPositional = false;
    for (qsizetype index = 0; index < arguments.size(); ++index) {
        const QString &word = arguments[index];
        if (word == u"--"_s && !onlyPositional) {
            onlyPositional = true;
        } else if (!onlyPositional && word.size() > 1 && word.startsWith(u'-')) {
            const qsizetype equals = word.startsWith(u"--"_s) ? word.indexOf(u'=') : -1;
            const QString flag = equals < 0 ? word : word.first(equals);
            const QList<Option> options = optionsOf(*command);
            const auto option = std::ranges::find_if(options, [&](const Option &o) { return o.flags.contains(flag); });
            if (option == options.end()) {
                parsed.error = u"unexpected argument '%1'"_s.arg(word);
                return parsed;
            }
            if (option->flags == HELP.flags) {
                parsed.help = true;
                return parsed;
            }
            QStringList &values = parsed.values[option->flags.last()];
            if (option->value.isEmpty() && equals >= 0) {
                parsed.error = u"'%1' takes no value"_s.arg(flag);
                return parsed;
            }
            if (option->value.isEmpty())
                continue;
            if (equals < 0 && index + 1 == arguments.size()) {
                parsed.error = u"a value is required for '%1 <%2>'"_s.arg(flag, option->value);
                return parsed;
            }
            values = {equals < 0 ? arguments[++index] : word.sliced(equals + 1)};
        } else if (!command->commands.isEmpty()) {
            const Command *next = find(*command, {word});
            if (next == nullptr) {
                parsed.error = u"unrecognized command '%1'"_s.arg(word);
                return parsed;
            }
            command = next;
            parsed.path.append(word);
        } else {
            positional.append(word);
        }
    }
    for (const Argument &argument : command->arguments) {
        if (argument.many) {
            if (!positional.isEmpty())
                parsed.values[argument.name] = std::exchange(positional, {});
            continue;
        }
        if (positional.isEmpty()) {
            if (!argument.optional) {
                parsed.error = u"the argument %1 is required"_s.arg(placeholder(argument));
                return parsed;
            }
            continue;
        }
        const QString value = positional.takeFirst();
        if (!argument.choices.isEmpty() && !argument.choices.contains(value)) {
            parsed.error = u"invalid value '%1' for %2 [possible values: %3]"_s.arg(value, placeholder(argument),
                                                                                    argument.choices.join(u", "_s));
            return parsed;
        }
        parsed.values[argument.name] = {value};
    }
    if (!positional.isEmpty())
        parsed.error = u"unexpected argument '%1'"_s.arg(positional.first());
    return parsed;
}

Styles Styles::colored()
{
    return {u"\033[1;4m"_s, u"\033[1m"_s, u"\033[1;31m"_s, u"\033[0m"_s};
}

QString usage(const Command &command, const QString &program)
{
    QStringList parts = {program};
    if (!optionsOf(command).isEmpty())
        parts.append(u"[OPTIONS]"_s);
    for (const Argument &argument : command.arguments)
        parts.append(placeholder(argument));
    if (!command.commands.isEmpty())
        parts.append(u"[COMMAND]"_s);
    return parts.join(u' ');
}

QString helpText(const Command &command, const QString &program, const Styles &styles)
{
    QString text = u"%1\n\n%2Usage:%3 %4%5%3%6\n"_s.arg(command.help, styles.header, styles.reset, styles.literal,
                                                        program, usage(command, program).sliced(program.size()));
    const auto section = [&](const QString &title, const QList<std::pair<QString, QString>> &rows) {
        if (rows.isEmpty())
            return;
        qsizetype width = 0;
        for (const auto &[name, help] : rows)
            width = std::max(width, name.size());
        text += u"\n%1%2:%3\n"_s.arg(styles.header, title, styles.reset);
        for (const auto &[name, help] : rows) {
            const QString padding(help.isEmpty() ? 0 : width - name.size() + 2, u' ');
            text += u"  "_s + styles.literal + name + styles.reset + padding + help + u'\n';
        }
    };
    QList<std::pair<QString, QString>> rows;
    for (const Command &child : command.commands)
        rows.append({child.name, child.help});
    section(u"Commands"_s, std::exchange(rows, {}));
    for (const Argument &argument : command.arguments) {
        const QString choices = argument.choices.isEmpty()
                                    ? QString()
                                    : u" [possible values: %1]"_s.arg(argument.choices.join(u", "_s));
        rows.append({placeholder(argument), argument.help + choices});
    }
    section(u"Arguments"_s, std::exchange(rows, {}));
    for (const Option &option : optionsOf(command)) {
        QString flags = option.flags.join(u", "_s);
        // Indent options without a short flag, so that all long flags are aligned
        if (option.flags.first().startsWith(u"--"_s))
            flags.prepend(u"    "_s);
        rows.append({option.value.isEmpty() ? flags : u"%1 <%2>"_s.arg(flags, option.value), option.help});
    }
    section(u"Options"_s, rows);
    return text;
}

QString errorText(const Command &command, const QString &program, const QString &error, const Styles &styles)
{
    return u"%1error:%2 %3\n\n%4Usage:%2 %5\n\nFor more information, try '%6--help%2'.\n"_s.arg(
        styles.error, styles.reset, error, styles.header, usage(command, program), styles.literal);
}

} // namespace cli
