#include "services/process/program_run.h"

#include "core/background.h"

#include <QJsonValue>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSemaphore>
#include <QThread>
#include <QUuid>

namespace {

// If a program writes more than this, it is stopped, so that it can't use up the memory of YASB
constexpr qsizetype MOST_OUTPUT = 16 * 1024 * 1024;
constexpr qsizetype MOST_ERRORS = 1024 * 1024;
// How much is read at once. A program that prints faster than it is read has to wait.
constexpr qsizetype PIECE = 16 * 1024;
// How long to wait for the end of the output, because a program that was started by this one can keep it open
constexpr auto LAST_OUTPUT = std::chrono::seconds(1);
constexpr auto LONGEST_EXIT = std::chrono::seconds(3);

QVariant parseJson(QByteArrayView json, const QString &what)
{
    QJsonParseError error;
    const QJsonValue value = QJsonValue::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError)
        throw background::Failure{u"%1 is not JSON: %2 at %3"_s.arg(what, error.errorString()).arg(error.offset)};
    return value.toVariant();
}

QThread *programsThread()
{
    static QThread *const thread = background::startEventThread(u"Programs"_s);
    return thread;
}

QString withUnixLines(QString text)
{
    return text.replace(u"\r\n"_s, u"\n"_s);
}

} // namespace

ProgramRun::ProgramRun(const Process::Settings &settings)
    : m_settings(settings)
    , m_process(this)
    , m_timeout(this)
    , m_lastOutput(this)
{
    connect(&m_process, &QProcess::finished, this, [this] {
        m_programEnded = true;
        m_lastOutput.start(LAST_OUTPUT);
        endIfRead();
    });
    m_lastOutput.setSingleShot(true);
    connect(&m_lastOutput, &QTimer::timeout, this, &ProgramRun::endIfRead);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError problem) {
        if (problem != QProcess::FailedToStart)
            return;
        // The text from Windows after the one from Qt
        const QString text = m_process.errorString();
        fail(u"Could not start %1: %2"_s.arg(programName(m_settings.command), text.sliced(text.indexOf(u": "_s) + 2)));
    });
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this,
            [this] { stopProgram(u"Stopped after %1 ms"_s.arg(m_settings.timeout)); });
    moveToThread(programsThread());
}

ProgramRun::~ProgramRun()
{
    m_process.disconnect(this);
}

QString ProgramRun::programName(const QVariant &command)
{
    if (command.typeId() == QMetaType::QStringList)
        return command.toStringList().value(0);
    const QString line = command.toString().trimmed();
    return line.startsWith(u'"') ? line.sliced(1).section(u'"', 0, 0) : line.section(u' ', 0, 0);
}

void ProgramRun::start()
{
    QMetaObject::invokeMethod(this, &ProgramRun::startProgram, Qt::QueuedConnection);
}

void ProgramRun::stop(const QString &reason)
{
    QMetaObject::invokeMethod(this, [this, reason] { stopProgram(reason); }, Qt::QueuedConnection);
}

void ProgramRun::abandon()
{
    QMetaObject::invokeMethod(this, &ProgramRun::abandonProgram, Qt::QueuedConnection);
}

void ProgramRun::abandonBeforeExit()
{
    // Shared by all programs, so the total wait is limited
    static const QDeadlineTimer deadline(LONGEST_EXIT);
    const auto stopped = std::make_shared<QSemaphore>();
    QMetaObject::invokeMethod(
        this,
        [this, stopped] {
            abandonProgram();
            stopped->release();
        },
        Qt::QueuedConnection);
    if (!stopped->tryAcquire(1, deadline))
        qWarning() << "Windows is still starting a program, so YASB exits without stopping it";
}

void ProgramRun::readOn()
{
    QMetaObject::invokeMethod(
        this,
        [this] {
            m_paused = false;
            if (m_programEnded)
                endIfRead();
            else
                readOutput();
        },
        Qt::QueuedConnection);
}

win::Handle ProgramRun::openChannel(QLocalSocket *&channel)
{
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(u"yasb-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces)))
        return {};
    SECURITY_ATTRIBUTES inherited{sizeof inherited, nullptr, TRUE};
    win::Handle programsEnd(CreateFileW(win::wide(server.fullServerName()), GENERIC_WRITE | FILE_READ_ATTRIBUTES, 0,
                                        &inherited, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    // It is already connected, so this doesn't wait
    if (programsEnd.get() == INVALID_HANDLE_VALUE || !server.waitForNewConnection(0))
        return {};
    channel = server.nextPendingConnection();
    channel->setParent(this);
    channel->setReadBufferSize(PIECE);
    return programsEnd;
}

void ProgramRun::startProgram()
{
    m_elapsed.start();
    m_decoder = TextDecoder::forName(m_settings.encoding);
    if (!m_decoder) {
        fail(u"Unknown encoding %1"_s.arg(m_settings.encoding));
        return;
    }
    if (m_settings.command.typeId() == QMetaType::QStringList) {
        const QStringList command = m_settings.command.toStringList();
        m_process.setProgram(command.first());
        m_process.setArguments(command.sliced(1));
    } else {
        // Pass the command line to Windows unchanged, because every program parses its own arguments
        QString line = m_settings.command.toString();
        m_process.setProgram(programName(line));
        if (m_settings.shell) {
            const QString shell = qEnvironmentVariable("ComSpec", u"cmd.exe"_s);
            // /d skips AutoRun scripts. With /s, cmd only removes the outer quotes and keeps the rest of the command
            // unchanged.
            line = u"\"%1\" /d /s /c \"%2\""_s.arg(shell, line);
            m_process.setProgram(shell);
        }
        m_commandLine = line.toStdWString();
    }
    const win::Handle outputEnd = openChannel(m_outputChannel), errorEnd = openChannel(m_errorChannel);
    if (outputEnd == nullptr || errorEnd == nullptr) {
        fail(u"Could not read the output of %1"_s.arg(programName(m_settings.command)));
        return;
    }
    connect(m_outputChannel, &QLocalSocket::readyRead, this, &ProgramRun::readOutput);
    connect(m_errorChannel, &QLocalSocket::readyRead, this, &ProgramRun::readErrors);
    connect(m_outputChannel, &QLocalSocket::disconnected, this, &ProgramRun::endIfRead, Qt::QueuedConnection);
    connect(m_errorChannel, &QLocalSocket::disconnected, this, &ProgramRun::endIfRead, Qt::QueuedConnection);
    m_process.setProcessChannelMode(QProcess::ForwardedChannels);
    m_process.setCreateProcessArgumentsModifier([&](QProcess::CreateProcessArguments *arguments) {
        arguments->flags |= CREATE_NO_WINDOW;
        arguments->startupInfo->hStdOutput = outputEnd.get();
        arguments->startupInfo->hStdError = errorEnd.get();
        if (!m_commandLine.empty())
            arguments->arguments = m_commandLine.data();
    });
    // There is no input, so programs that try to read it get the end of the file instead of waiting
    m_process.setStandardInputFile(QProcess::nullDevice());
    if (!m_settings.workingDirectory.isEmpty())
        m_process.setWorkingDirectory(m_settings.workingDirectory);
    m_process.start(QIODevice::ReadOnly);
    m_process.setCreateProcessArgumentsModifier({});
    // The timeout starts when the program has been started
    if (m_settings.timeout > 0 && m_process.state() != QProcess::NotRunning)
        m_timeout.start(m_settings.timeout);
}

void ProgramRun::stopProgram(const QString &reason)
{
    if (m_reason.isEmpty())
        m_reason = reason;
    m_process.kill();
}

void ProgramRun::abandonProgram()
{
    disconnect();
    if (m_process.state() == QProcess::NotRunning) {
        deleteLater();
        return;
    }
    connect(&m_process, &QProcess::finished, this, &QObject::deleteLater);
    stopProgram(u"Stopped"_s);
}

void ProgramRun::readOutput()
{
    // Once the program is stopped, the rest doesn't matter
    if (m_paused || !m_reason.isEmpty())
        return;
    m_output.append(m_outputChannel->readAll());
    if (streams()) {
        const QByteArray printed = std::exchange(m_output, {});
        QList<Line> lines;
        qsizetype start = 0;
        for (qsizetype end = printed.indexOf('\n'); end >= 0; end = printed.indexOf('\n', start)) {
            if (const auto line = readLine(QByteArrayView(printed).sliced(start, end - start)))
                lines.append(*line);
            start = end + 1;
        }
        m_output = printed.sliced(start);
        if (!lines.isEmpty()) {
            m_paused = true;
            emit linesRead(lines);
        }
    }
    if (m_output.size() > MOST_OUTPUT) {
        m_output.clear();
        stopProgram(u"Printed more than %1 MB"_s.arg(MOST_OUTPUT / (1024 * 1024)));
    }
}

void ProgramRun::readErrors()
{
    // Read everything, because the program would block if the pipe is full, but only keep the beginning
    const QByteArray errors = m_errorChannel->readAll();
    m_errors.append(errors.first(std::min(errors.size(), MOST_ERRORS - m_errors.size())));
}

std::optional<ProgramRun::Line> ProgramRun::readLine(QByteArrayView line)
{
    QString text = m_decoder->decode(line);
    while (text.endsWith(u'\r'))
        text.chop(1);
    if (m_settings.format == u"lines"_s)
        return Line{text, {}};
    if (text.trimmed().isEmpty())
        return std::nullopt;
    try {
        return Line{parseJson(text.toUtf8(), u"A line"_s), {}};
    } catch (const background::Failure &failure) {
        return Line{{}, failure.text};
    }
}

void ProgramRun::fail(const QString &problem)
{
    m_timeout.stop();
    exitCode = -1;
    error = problem;
    duration = int(m_elapsed.elapsed());
    emit ended();
}

void ProgramRun::endIfRead()
{
    if (!m_programEnded)
        return;
    readErrors();
    const bool isLate = !m_lastOutput.isActive();
    if (!isLate)
        readOutput();
    const auto isRead = [](const QLocalSocket *channel) {
        return channel->state() == QLocalSocket::UnconnectedState && channel->bytesAvailable() == 0;
    };
    if (!m_reason.isEmpty() || (!m_paused && (isLate || (isRead(m_outputChannel) && isRead(m_errorChannel)))))
        end();
}

void ProgramRun::end()
{
    m_programEnded = false;
    m_lastOutput.stop();
    m_timeout.stop();
    if (streams() && !m_output.isEmpty()) {
        if (const auto line = readLine(std::exchange(m_output, {})))
            emit linesRead({*line});
    }

    error = m_reason;
    exitCode = m_reason.isEmpty() ? m_process.exitCode() : 1;
    duration = int(m_elapsed.elapsed());
    errorOutput = withUnixLines(m_decoder->decode(m_errors));
    if (error.isEmpty() && exitCode != 0) {
        const QString first = errorOutput.trimmed().section(u'\n', 0, 0);
        error = u"Exited with code %1"_s.arg(exitCode) + (first.isEmpty() ? QString() : u": "_s + first);
    }
    if (error.isEmpty() && !streams()) {
        QString text = withUnixLines(m_decoder->decode(m_output));
        while (text.endsWith(u'\n'))
            text.chop(1);
        try {
            if (m_settings.format == u"json"_s)
                data = parseJson(text.toUtf8(), u"The output"_s);
            output = text;
        } catch (const background::Failure &failure) {
            error = failure.text;
        }
    }
    emit ended();
}
