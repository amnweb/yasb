#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// Gives QML access to the alarms and timers. All instances share the same ones. Times are in milliseconds since 1970.
class AlarmClock : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // [{id, hour, minute, days, name, on, snoozedUntil}], sorted by time
    Q_PROPERTY(QVariantList alarms READ alarms NOTIFY alarmsChanged)
    // {id, kind: alarm or timer, name, at, duration} or null. Only set in the first instance.
    Q_PROPERTY(QVariant ringing READ ringing NOTIFY ringingChanged)
    // [{id, name, duration, endsAt, paused}], sorted by the remaining time. Paused timers are at the end.
    Q_PROPERTY(QVariantList timers READ timers NOTIFY timersChanged)
    Q_PROPERTY(double now READ now NOTIFY nowChanged)
    Q_PROPERTY(QString soundFile READ soundFile WRITE setSoundFile NOTIFY settingsChanged)
    Q_PROPERTY(int soundSeconds READ soundSeconds WRITE setSoundSeconds NOTIFY settingsChanged)
    // The time between the start of two sounds, in milliseconds
    Q_PROPERTY(int soundInterval READ soundInterval WRITE setSoundInterval NOTIFY settingsChanged)

public:
    explicit AlarmClock(QObject *parent = nullptr);

    QVariantList alarms() const;
    QVariant ringing() const;
    QVariantList timers() const;
    double now() const;
    QString soundFile() const { return m_soundFile; }
    void setSoundFile(const QString &file);
    int soundSeconds() const { return m_soundSeconds; }
    void setSoundSeconds(int seconds);
    int soundInterval() const { return m_soundInterval; }
    void setSoundInterval(int interval);

    // An ID of 0 adds a new alarm. days contains numbers from 0 (Monday) to 6. If it is empty, the alarm rings once.
    Q_INVOKABLE void saveAlarm(int id, int hour, int minute, const QVariantList &days, const QString &name);
    Q_INVOKABLE void removeAlarm(int id);
    Q_INVOKABLE void turnAlarm(int id, bool on);
    Q_INVOKABLE void runTimer(int seconds, const QString &name);
    Q_INVOKABLE void pauseTimer(int id);
    Q_INVOKABLE void resumeTimer(int id);
    Q_INVOKABLE void cancelTimer(int id);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void snooze(int minutes);

Q_SIGNALS:
    void alarmsChanged();
    void timersChanged();
    void nowChanged();
    void ringingChanged();
    void settingsChanged();

private:
    QString m_soundFile;
    int m_soundSeconds = 60;
    int m_soundInterval = 3000;
};
