#pragma once

#include "core/text_decoder.h"
#include "services/process/process_runner.h"
#include "win/handle.h"

#include <QElapsedTimer>
#include <QProcess>
#include <QTimer>

class QLocalSocket;

// A single run of a Process. All runs share a background thread, because starting a program can take seconds when an
// antivirus program scans it. If the Process is deleted, this object exists until the program has ended.
class ProgramRun : public QObject
{
    Q_OBJECT

public:
    explicit ProgramRun(const Process::Settings &settings);
    ~ProgramRun() override;

    // These functions can be called from any thread. The calls are processed in order.
    void start();
    // If it is called several times, the first reason is used
    void stop(const QString &reason);
    // Stops the program and deletes this object after it has ended
    void abandon();
    // Like abandon(), but waits up to 3 seconds until the program has been told to stop. Used when YASB exits.
    void abandonBeforeExit();
    // Must be called after linesRead() was handled, because nothing more is read until then
    void readOn();

    // A line of the output, or the error if it couldn't be parsed
    struct Line
    {
        QVariant value;
        QString error;
    };

    // Results for the receiver of ended(). They don't change after that.
    int exitCode = 0;
    QString error;
    QVariant output;
    QString errorOutput;
    QVariant data;
    int duration = 0;

    // Returns the program name of a command without quotes
    static QString programName(const QVariant &command);

Q_SIGNALS:
    void linesRead(const QList<ProgramRun::Line> &lines);
    void ended();

private:
    // These functions run on the background thread
    void startProgram();
    void stopProgram(const QString &reason);
    void abandonProgram();
    // Creates the channel for the output or the errors of the program, and returns the end for the program
    win::Handle openChannel(QLocalSocket *&channel);
    bool streams() const { return m_settings.format == u"lines"_s || m_settings.format == u"jsonLines"_s; }
    void readOutput();
    void readErrors();
    std::optional<Line> readLine(QByteArrayView line);
    // Ends the run when the program has ended and everything it has printed was read
    void endIfRead();
    void end();
    void fail(const QString &error);

    Process::Settings m_settings;
    std::optional<TextDecoder> m_decoder;
    // The command line for CreateProcess, which requires a writable buffer
    std::wstring m_commandLine;
    QProcess m_process;
    // QProcess reads without a limit until the program pauses, so these read the output and the errors instead
    QLocalSocket *m_outputChannel = nullptr;
    QLocalSocket *m_errorChannel = nullptr;
    // The receiver of linesRead() is still busy
    bool m_paused = false;
    bool m_programEnded = false;
    QTimer m_timeout;
    QTimer m_lastOutput;
    QElapsedTimer m_elapsed;
    // Output that hasn't been split into lines yet. Only used for line formats.
    QByteArray m_output;
    QByteArray m_errors;
    QString m_reason;
};
