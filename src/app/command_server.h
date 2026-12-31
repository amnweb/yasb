#pragma once

#include <QList>
#include <QLocalServer>
#include <QObject>

class BarManager;
class QLocalSocket;

namespace pipes {
// The named pipes between yasbc and YASB. One receives commands, the other one sends the log as text.
inline constexpr char COMMANDS[] = "yasb_pipe_cli";
inline constexpr char LOG[] = "yasb_pipe_log";
inline constexpr char ACCEPTED[] = "ACK";
} // namespace pipes

// Runs the commands sent by yasbc
class CommandServer : public QObject
{
    Q_OBJECT

public:
    explicit CommandServer(QObject *parent = nullptr);
    ~CommandServer() override;

    // The bars for the show, hide and toggle commands. Without them these commands do nothing.
    void setBars(BarManager *bars) { m_bars = bars; }

    struct Command
    {
        QString name;
        QString screen;

        bool operator==(const Command &) const = default;
    };
    static Command parse(const QString &text);

private:
    bool listen(QLocalServer &server, const char *name);
    void takeCommand(QLocalSocket *client);
    void run(const Command &command);
    void sendLog(const QString &line);

    BarManager *m_bars = nullptr;
    QLocalServer m_commands;
    QLocalServer m_log;
    QList<QLocalSocket *> m_readers;
};
