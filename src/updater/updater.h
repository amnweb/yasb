#pragma once

#include "updater/outside.h"

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

#include <stop_token>

// The backend of the update window. Shows a new version and installs it.
class Updater : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Updater is created by YASB")
    Q_PROPERTY(QString heading READ heading CONSTANT)
    // In Markdown. Empty until loadChangelog() has finished.
    Q_PROPERTY(QString changelog READ changelog NOTIFY changelogChanged)
    // ready, downloading or installing
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    // The progress in percent, or -1 if the size is unknown
    Q_PROPERTY(int progress READ progress NOTIFY stateChanged)
    Q_PROPERTY(QString status READ status NOTIFY stateChanged)

public:
    // exit is called to exit YASB when the installer has started
    Updater(updater::Release release, updater::Outside outside, std::function<void()> exit, QObject *parent = nullptr);
    ~Updater() override;

    QString heading() const;
    QString changelog() const { return m_changelog; }
    QString state() const { return m_state; }
    int progress() const { return m_progress; }
    QString status() const { return m_status; }

    Q_INVOKABLE void loadChangelog();
    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();

Q_SIGNALS:
    void changelogChanged();
    void stateChanged();

private:
    void set(const QString &state, const QString &status, int progress = 0);

    const updater::Release m_release;
    const updater::Outside m_outside;
    const std::function<void()> m_exit;
    QString m_changelog;
    QString m_state = u"ready"_s;
    int m_progress = 0;
    QString m_status;
    std::stop_source m_stop;
};
