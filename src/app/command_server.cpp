#include "app/command_server.h"

#include "app/lifecycle.h"
#include "bar/bar_manager.h"
#include "bar/bar_window.h"
#include "core/log.h"

#include <QLocalSocket>

namespace {

// Clients that stop reading, for example a terminal with selected text, are disconnected when this much data is waiting
constexpr qint64 MAX_UNREAD = 4 * 1024 * 1024;

} // namespace

CommandServer::CommandServer(QObject *parent)
    : QObject(parent)
{
    connect(&m_commands, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_commands.nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            connect(client, &QLocalSocket::readyRead, this, [this, client] { takeCommand(client); });
            // The command may have arrived before readyRead was connected
            if (client->bytesAvailable() > 0)
                takeCommand(client);
        }
    });
    connect(&m_log, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_log.nextPendingConnection()) {
            m_readers.append(client);
            connect(client, &QLocalSocket::disconnected, this, [this, client] {
                m_readers.removeOne(client);
                client->deleteLater();
            });
        }
        logging::setListener([this](const QString &line) {
            QMetaObject::invokeMethod(this, [this, line] { sendLog(line); }, Qt::QueuedConnection);
        });
    });
    if (listen(m_commands, pipes::COMMANDS) && listen(m_log, pipes::LOG))
        qInfo() << "CLI server started";
}

CommandServer::~CommandServer()
{
    logging::setListener({});
    m_commands.close();
    m_log.close();
    for (QLocalSocket *reader : std::exchange(m_readers, {})) {
        disconnect(reader, nullptr, this, nullptr);
        reader->flush();
    }
}

bool CommandServer::listen(QLocalServer &server, const char *name)
{
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (server.listen(QString::fromLatin1(name)))
        return true;
    qCritical().noquote() << u"The CLI pipe %1 could not open: %2"_s.arg(QLatin1StringView(name), server.errorString());
    return false;
}

void CommandServer::takeCommand(QLocalSocket *client)
{
    const QString text = QString::fromUtf8(client->readAll()).trimmed();
    qInfo().noquote() << "CLI server received command:" << text;
    // Reply before running the command, because it can exit YASB
    const Command command = parse(text);
    static const QStringList known = {u"stop"_s, u"reload"_s, u"show-bar"_s, u"hide-bar"_s, u"toggle-bar"_s};
    const bool accepted = known.contains(command.name);
    client->write(accepted ? pipes::ACCEPTED : "CLI Unknown Command");
    client->flush();
    client->disconnectFromServer();
    if (accepted)
        run(command);
}

CommandServer::Command CommandServer::parse(const QString &text)
{
    // Names of screens can contain spaces, so the name is the rest of the line
    static const QRegularExpression pattern(uR"(^(\S+)(?:\s+(?:--screen|-s)\s+(.*\S))?\s*$)"_s);
    const QRegularExpressionMatch match = pattern.match(text.trimmed());
    return {match.captured(1).toLower(), match.captured(2)};
}

void CommandServer::run(const Command &command)
{
    if (command.name == u"reload"_s)
        lifecycle::restart(u"Reloading Application from CLI..."_s);
    else if (command.name == u"stop"_s)
        lifecycle::exit(u"Exiting Application from CLI..."_s);
    else if (m_bars == nullptr)
        return;
    else if (command.name == u"show-bar"_s)
        m_bars->runAction(BarAction::Show, command.screen);
    else if (command.name == u"hide-bar"_s)
        m_bars->runAction(BarAction::Hide, command.screen);
    else if (command.name == u"toggle-bar"_s)
        m_bars->runAction(BarAction::Toggle, command.screen);
}

void CommandServer::sendLog(const QString &line)
{
    const QByteArray bytes = line.toUtf8() + '\n';
    const QList<QLocalSocket *> readers = m_readers;
    for (QLocalSocket *reader : readers) {
        if (reader->bytesToWrite() > MAX_UNREAD)
            reader->abort();
        else
            reader->write(bytes);
    }
    if (m_readers.isEmpty())
        logging::setListener({});
}
