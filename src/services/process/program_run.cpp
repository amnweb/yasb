#include "services/process/program_run.h"

#include "core/background.h"

#include <QJsonValue>
#include <QSemaphore>
#include <QThread>

namespace {

// If a program writes more than this, it is stopped, so that it can't use up the memory of YASB
constexpr qsizetype MOST_OUTPUT = 16 * 1024 * 1024;
constexpr qsizetype MOST_ERRORS = 1024 * 1024;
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
{
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &ProgramRun::readOutput);
    connect(&m_process, &QProcess::readyReadStandardError, this, &ProgramRun::readErrors);
    connect(&m_process, &QProcess::finished, this, &ProgramRun::end);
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
    m_process.setCreateProcessArgumentsModifier([this](QProcess::CreateProcessArguments *arguments) {
        arguments->flags |= CREATE_NO_WINDOW;
        if (!m_commandLine.empty())
            arguments->arguments = m_commandLine.data();
    });
    // There is no input, so programs that try to read it get the end of the file instead of waiting
    m_process.setStandardInputFile(QProcess::nullDevice());
    if (!m_settings.workingDirectory.isEmpty())
        m_process.setWorkingDirectory(m_settings.workingDirectory);
    m_process.start(QIODevice::ReadOnly);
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
    m_output.append(m_process.readAllStandardOutput());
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
        if (!lines.isEmpty())
            emit linesRead(lines);
    }
    if (m_output.size() > MOST_OUTPUT) {
        m_output.clear();
        stopProgram(u"Printed more than %1 MB"_s.arg(MOST_OUTPUT / (1024 * 1024)));
    }
}

void ProgramRun::readErrors()
{
    // Read everything, because the program would block if the pipe is full, but only keep the beginning
    const QByteArray errors = m_process.readAllStandardError();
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

void ProgramRun::end()
{
    m_timeout.stop();
    readErrors();
    readOutput();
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
