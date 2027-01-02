#include "services/komorebi/komorebi_listener.h"

#include "core/background.h"
#include "win/system/process.h"

#include <QDebug>
#include <QJsonDocument>
#include <QProcess>
#include <QUuid>

namespace {

constexpr DWORD BUFFER_SIZE = 512 * 1024;
// How often to look for komorebi while it isn't running
constexpr DWORD LOOK_INTERVAL = 5000;
constexpr DWORD RECONNECT_DELAY = 3000;
constexpr DWORD STATE_DELAY = 2000;
constexpr int COMMAND_TIMEOUT = 500;

// Runs komorebic and returns its output. If it fails, it returns nothing and sets error.
std::optional<QByteArray> komorebic(const QStringList &arguments, QString &error)
{
    QProcess process;
    process.start(u"komorebic.exe"_s, arguments, QIODevice::ReadOnly);
    if (!process.waitForFinished(COMMAND_TIMEOUT)) {
        error = process.error() == QProcess::Timedout ? u"komorebic did not answer in time"_s : process.errorString();
        process.kill();
        process.waitForFinished(COMMAND_TIMEOUT);
        return std::nullopt;
    }
    if (process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0)
        return process.readAllStandardOutput();
    error = QString::fromUtf8(process.readAllStandardError()).simplified();
    if (error.isEmpty())
        error = u"komorebic failed"_s;
    return std::nullopt;
}

} // namespace

KomorebiCommands KomorebiCommands::ofKomorebic()
{
    return {.isRunning = [] { return win::isProcessRunning(u"komorebi.exe"_s); },
            .state = []() -> std::optional<QJsonObject> {
                QString error;
                const auto output = komorebic({u"state"_s}, error);
                const QJsonDocument state = QJsonDocument::fromJson(output.value_or(QByteArray()));
                return state.isObject() ? std::optional(state.object()) : std::nullopt;
            },
            .subscribe =
                [](const QString &pipe) {
                    QString error;
                    komorebic({u"subscribe"_s, pipe}, error);
                    return error;
                },
            .focus =
                [](int monitor, int workspace) {
                    QString error;
                    if (!komorebic({u"focus-monitor-workspace"_s, QString::number(monitor), QString::number(workspace)},
                                   error))
                        qWarning().noquote() << "Could not switch komorebi's workspace:" << error;
                }};
}

struct KomorebiListener::Thread
{
    KomorebiCommands commands;
    Receiver receive;
    win::Handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    // Komorebi removes a pipe from its list when the pipe is closed, so use a new name every time
    QString pipeName = u"yasb-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);

    // Returns false if the thread should stop
    bool wait(DWORD milliseconds) const { return WaitForSingleObject(stop.get(), milliseconds) == WAIT_TIMEOUT; }

    void run() const
    {
        do {
            win::PipeServer pipe(uR"(\\.\pipe\)"_s + pipeName, BUFFER_SIZE, stop.get());
            if (!pipe.isValid())
                qCritical().noquote() << "Could not create the pipe for komorebi:" << win::errorText();
            else if (subscribe() && pipe.connect())
                follow(pipe);
            receive(std::nullopt);
        } while (wait(RECONNECT_DELAY));
    }

    // Waits until komorebi accepts the subscription. Returns false if the thread should stop.
    bool subscribe() const
    {
        bool told = false, paused = false;
        do {
            QString error;
            if (commands.isRunning()) {
                const auto state = commands.state();
                if (state && (*state)[u"is_paused"_s].toBool()) {
                    // A paused komorebi ignores new subscriptions but still reports success
                    if (!std::exchange(paused, true))
                        qInfo() << "Komorebi is paused, YASB connects once it resumes";
                    receive(state);
                    continue;
                }
                error = commands.subscribe(pipeName);
                if (error.isEmpty())
                    return true;
            }
            // Komorebi was closed while it was paused
            if (std::exchange(paused, false))
                receive(std::nullopt);
            if (std::exchange(told, true))
                continue;
            // Error 10061 means that komorebi is starting or closing
            if (error.isEmpty() || error.contains(u"(os error 10061)"_s))
                qInfo() << "Komorebi is not running, YASB connects once it starts";
            else
                qWarning().noquote() << "Komorebi could not subscribe YASB's pipe:" << error;
        } while (wait(LOOK_INTERVAL));
        return false;
    }

    void follow(win::PipeServer &pipe) const
    {
        qInfo() << "Connected to komorebi";
        std::optional<QJsonObject> state;
        while (!(state = commands.state())) {
            qWarning() << "Komorebi did not give its state, YASB asks again";
            if (!wait(STATE_DELAY))
                return;
        }
        receive(state);
        while (const auto message = pipe.read()) {
            if (message->trimmed().isEmpty())
                continue;
            QJsonParseError error;
            const QJsonObject notification = QJsonDocument::fromJson(*message, &error).object();
            if (const QJsonObject after = notification[u"state"_s].toObject(); !after.isEmpty())
                receive(after);
            else
                qWarning().noquote() << "Komorebi sent something YASB could not read:" << error.errorString();
        }
        if (wait(0))
            qInfo() << "Komorebi has quit, YASB connects again once it runs";
    }
};

KomorebiListener::KomorebiListener(const KomorebiCommands &commands, const Receiver &receive)
    : m_thread(new Thread{.commands = commands, .receive = receive})
{
    background::start([thread = m_thread] { thread->run(); });
}

KomorebiListener::~KomorebiListener()
{
    SetEvent(m_thread->stop.get());
}
