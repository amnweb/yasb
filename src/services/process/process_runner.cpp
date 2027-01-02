#include "services/process/process_runner.h"

#include "services/process/program_run.h"
#include "win/shell/shell.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QJSValue>

namespace {

const QStringList FORMATS{u"text"_s, u"json"_s, u"lines"_s, u"jsonLines"_s};

bool isEmpty(const QVariant &command)
{
    return command.typeId() == QMetaType::QStringList ? command.toStringList().isEmpty()
                                                      : command.toString().trimmed().isEmpty();
}

} // namespace

Process::Process(QObject *parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (m_active && m_interval > 0)
            run();
    });
    // Runs when QML has set all properties
    m_timer.start(0);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        if (ProgramRun *run = std::exchange(m_run, nullptr))
            run->abandonBeforeExit();
    });
}

Process::~Process()
{
    if (m_run != nullptr)
        m_run->abandon();
}

void Process::setCommand(const QVariant &command)
{
    const QVariant value = command.metaType() == QMetaType::fromType<QJSValue>() ? command.value<QJSValue>().toVariant()
                                                                                 : command;
    // Convert a list from QML
    if (value.typeId() == QMetaType::QString)
        change(m_settings.command, value);
    else
        change(m_settings.command, QVariant(value.toStringList()));
}

void Process::setInterval(int interval)
{
    if (change(m_interval, interval))
        m_timer.start(0);
}

void Process::setActive(bool active)
{
    if (change(m_active, active))
        m_timer.start(0);
}

void Process::run()
{
    m_timer.stop();
    if (m_run != nullptr || isEmpty(m_settings.command))
        return;
    Settings settings = m_settings;
    if (settings.command.typeId() == QMetaType::QString)
        settings.command = settings.command.toString().trimmed();
    if (!FORMATS.contains(settings.format))
        settings.format = u"text"_s;
    m_run = new ProgramRun(settings);
    connect(m_run, &ProgramRun::linesRead, this, [this](const QList<ProgramRun::Line> &lines) {
        for (const ProgramRun::Line &line : lines) {
            if (!showLine(line.value, line.error))
                return;
        }
        if (m_run != nullptr)
            m_run->readOn();
    });
    connect(m_run, &ProgramRun::ended, this, &Process::showEnd);
    m_lastRun = double(QDateTime::currentMSecsSinceEpoch());
    m_run->start();
    emit changed();
}

void Process::start()
{
    const QString program = ProgramRun::programName(m_settings.command);
    if (program.isEmpty())
        return;
    QString parameters;
    if (m_settings.command.typeId() == QMetaType::QStringList) {
        parameters = win::joinArguments(m_settings.command.toStringList().sliced(1));
    } else {
        const QString line = m_settings.command.toString().trimmed();
        parameters = line.sliced(std::min(line.size(), program.size() + (line.startsWith(u'"') ? 2 : 0))).trimmed();
    }
    win::shellOpen(program, parameters, m_settings.workingDirectory);
}

void Process::kill()
{
    if (m_run != nullptr)
        m_run->stop(u"Stopped"_s);
}

// Returns false if this object was deleted in a handler of the signal
bool Process::showLine(const QVariant &line, const QString &error)
{
    const QPointer<Process> self(this);
    m_error = error;
    if (!error.isEmpty()) {
        emit changed();
        return self != nullptr;
    }
    if (m_settings.format == u"jsonLines"_s)
        m_data = line;
    else
        m_output = line;
    emit changed();
    if (self != nullptr)
        emit received(line);
    return self != nullptr;
}

void Process::showEnd()
{
    ProgramRun *run = std::exchange(m_run, nullptr);
    // YASB is exiting and has already abandoned this run, but the signal was still queued
    if (run == nullptr)
        return;
    m_exitCode = run->exitCode;
    m_duration = run->duration;
    m_errorOutput = run->errorOutput;
    m_error = run->error;
    if (m_error.isEmpty() && run->output.isValid()) {
        m_output = run->output;
        if (run->data.isValid())
            m_data = run->data;
    }
    run->deleteLater();
    if (!m_error.isEmpty() && m_error != u"Stopped"_s)
        qWarning().noquote() << "Command" << m_settings.command.toStringList().join(u' ') << "-" << m_error;
    const QPointer<Process> self(this);
    emit changed();
    if (self != nullptr) {
        if (m_error.isEmpty())
            emit finished(m_exitCode);
        else
            emit failed(m_error);
    }
    if (self != nullptr && m_active && m_interval > 0)
        m_timer.start(m_interval);
}
