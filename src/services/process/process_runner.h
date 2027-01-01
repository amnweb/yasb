#pragma once

#include <QObject>
#include <QTimer>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

class ProgramRun;

// Runs a program or command line for a widget. The output is available as text, as JSON or line by line while the
// program runs.
//
// Reading a JSON API every 10 minutes while the widget is visible:
//
//     Process {
//         id: ip
//         command: 'curl.exe -s -H "Authorization: Bearer KEY" https://api.ipinfo.io/lite/me'
//         format: "json"
//         interval: 600000
//         active: widget.visible
//     }
//     Text { text: ip.data?.country ?? (ip.error ? "offline" : "...") }
//
// Reading every line of a program that keeps running. With a list, it is started without cmd.exe, so kill() stops it:
//
//     Process {
//         command: ["ping", "-t", "example.com"]
//         format: "lines"
//         Component.onCompleted: run()
//         onReceived: line => console.log(line)
//     }
//
// Running a command on a click. It is started with cmd.exe, so pipes are supported:
//
//     Process { id: address; command: 'ipconfig | findstr /c:"IPv4"' }
//     Button { text: address.running ? "..." : address.output || "My address"; onClicked: address.run() }
//
// Opening an app without waiting for it or reading its output:
//
//     Process { id: terminal; command: "wt -p PowerShell" }
//     Button { onClicked: terminal.start() }
//
// Only the program itself is stopped, not the programs it has started. If a command line runs with cmd.exe, its program
// continues after cmd.exe was stopped, so use a list for programs that run for a long time.
class Process : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // A command line, or a list with the program and its arguments
    Q_PROPERTY(QVariant command READ command WRITE setCommand NOTIFY settingsChanged)
    // Whether to run a command line with cmd.exe, which is needed for pipes and commands such as echo
    Q_PROPERTY(bool shell READ shell WRITE setShell NOTIFY settingsChanged)
    Q_PROPERTY(QString workingDirectory READ workingDirectory WRITE setWorkingDirectory NOTIFY settingsChanged)
    // The time between two runs in milliseconds. If it is 0, the program only runs when run() is called.
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY settingsChanged)
    // Set this to false to pause the interval, for example while the widget is hidden
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY settingsChanged)
    // The maximum duration of a run in milliseconds. After that, the program is stopped. 0 means no limit.
    Q_PROPERTY(int timeout READ timeout WRITE setTimeout NOTIFY settingsChanged)
    // text or json for the whole output at the end, lines or jsonLines for every line as soon as it is printed
    Q_PROPERTY(QString format READ format WRITE setFormat NOTIFY settingsChanged)
    // The encoding of the output, for example utf-8 or cp1252. If it is empty, UTF-8 is tried first and then the code
    // page of the console.
    Q_PROPERTY(QString encoding READ encoding WRITE setEncoding NOTIFY settingsChanged)
    Q_PROPERTY(QVariant output READ output NOTIFY changed)
    Q_PROPERTY(QString errorOutput READ errorOutput NOTIFY changed)
    // The parsed output if format is json or jsonLines
    Q_PROPERTY(QVariant data READ data NOTIFY changed)
    Q_PROPERTY(int exitCode READ exitCode NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    // The error of the last run, or empty if it was successful. The output of the last successful run is kept after an
    // error.
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // The start time of the last run in milliseconds since 1970, and its duration
    Q_PROPERTY(double lastRun READ lastRun NOTIFY changed)
    Q_PROPERTY(int duration READ duration NOTIFY changed)

public:
    explicit Process(QObject *parent = nullptr);
    ~Process() override;

    QVariant command() const { return m_settings.command; }
    void setCommand(const QVariant &command);
    bool shell() const { return m_settings.shell; }
    void setShell(bool shell) { change(m_settings.shell, shell); }
    QString workingDirectory() const { return m_settings.workingDirectory; }
    void setWorkingDirectory(const QString &directory) { change(m_settings.workingDirectory, directory); }
    int interval() const { return m_interval; }
    void setInterval(int interval);
    bool active() const { return m_active; }
    void setActive(bool active);
    int timeout() const { return m_settings.timeout; }
    void setTimeout(int timeout) { change(m_settings.timeout, timeout); }
    QString format() const { return m_settings.format; }
    void setFormat(const QString &format) { change(m_settings.format, format); }
    QString encoding() const { return m_settings.encoding; }
    void setEncoding(const QString &encoding) { change(m_settings.encoding, encoding); }

    QVariant output() const { return m_output; }
    QString errorOutput() const { return m_errorOutput; }
    QVariant data() const { return m_data; }
    int exitCode() const { return m_exitCode; }
    bool running() const { return m_run != nullptr; }
    QString error() const { return m_error; }
    double lastRun() const { return m_lastRun; }
    int duration() const { return m_duration; }

    // Starts the program if it isn't already running
    Q_INVOKABLE void run();
    // Starts the program without waiting for it. There is no output, exit code or running state. Use this to open apps.
    Q_INVOKABLE void start();
    Q_INVOKABLE void kill();

    struct Settings
    {
        // Contains a QString or a QStringList
        QVariant command = QString();
        bool shell = true;
        QString workingDirectory;
        int timeout = 0;
        QString format = u"text"_s;
        QString encoding;
    };

Q_SIGNALS:
    void settingsChanged();
    void changed();
    // Emitted for every line. line is a text if format is lines, and the parsed value if it is jsonLines.
    void received(const QVariant &line);
    void finished(int exitCode);
    void failed(const QString &error);

private:
    template<typename T>
    bool change(T &setting, const T &value)
    {
        if (setting == value)
            return false;
        setting = value;
        emit settingsChanged();
        return true;
    }
    bool showLine(const QVariant &line, const QString &error);
    void showEnd();

    Settings m_settings;
    int m_interval = 0;
    bool m_active = true;
    QVariant m_output = QString();
    QString m_errorOutput;
    QVariant m_data;
    int m_exitCode = 0;
    QString m_error;
    double m_lastRun = 0;
    int m_duration = 0;
    ProgramRun *m_run = nullptr;
    // Starts the next run
    QTimer m_timer;
};
