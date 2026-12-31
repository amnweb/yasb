#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

// The command line of yasbc as data, used by the parser and the help
namespace cli {

struct Option
{
    // For example -s and --screen. The last flag is the name of the option.
    QStringList flags;
    QString help;
    // The placeholder for the value of an option, for example SCREEN. Empty for flags without a value.
    QString value = {};
};

struct Argument
{
    QString name;
    QString help;
    bool optional = false;
    bool many = false;
    QStringList choices = {};
};

struct Command
{
    QString name;
    QString help;
    QList<Argument> arguments = {};
    QList<Option> options = {};
    QList<Command> commands = {};
};

struct Parsed
{
    // The commands from the command line, for example addons and install
    QStringList path;
    // The values of arguments by name, and of options by their last flag. Flags without a value are stored with an
    // empty text.
    QMap<QString, QStringList> values;
    bool help = false;
    // The error, or an empty string if the command line is valid
    QString error;

    bool has(const QString &name) const { return values.contains(name); }
    QString value(const QString &name) const { return values.value(name).value(0); }
};

const Command &root();
Parsed parse(const Command &root, const QStringList &arguments);
// Finds the command at this path below root, or returns null. Every command that has subcommands also has a help
// command.
const Command *find(const Command &root, const QStringList &path);

// The color codes for the help. All empty for plain text.
struct Styles
{
    QString header, literal, error, reset;

    static Styles colored();
};

QString usage(const Command &command, const QString &program);
QString helpText(const Command &command, const QString &program, const Styles &styles);
QString errorText(const Command &command, const QString &program, const QString &error, const Styles &styles);

} // namespace cli
