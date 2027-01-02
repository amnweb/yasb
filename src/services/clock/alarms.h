#pragma once

#include <QList>
#include <QObject>
#include <QTimer>

#include <functional>

class AlarmClock;

// All times are in seconds since 1970
struct Alarm
{
    int id = 0;
    int hour = 0;
    int minute = 0;
    // 0 is Monday. If it is empty, the alarm rings once.
    QList<int> days;
    QString name;
    bool on = true;
    // The alarm rings at the first matching time after this
    double after = 0;
    // 0 if it isn't snoozed
    double snoozedUntil = 0;

    double nextRing(double time) const;
    // The most recent time before now that matches the time of the alarm
    double lastTime(double now) const;
};

struct Countdown
{
    int id = 0;
    QString name;
    // In seconds
    int duration = 0;
    // 0 while the timer is paused
    double endsAt = 0;
    // The remaining seconds while the timer is paused
    int paused = 0;
};

// An alarm or timer that is ringing, or waiting until the previous one was stopped
struct Ring
{
    int id = 0;
    bool isTimer = false;
    QString name;
    double at = 0;
    int duration = 0;
    double soundUntil = 0;
};

// Stores the alarms and timers for all instances of AlarmClock and saves them to disk
class AlarmService : public QObject
{
    Q_OBJECT

public:
    static AlarmService &instance();

    explicit AlarmService(QObject *parent = nullptr);

    const QList<Alarm> &alarms() const { return m_alarms; }
    const QList<Countdown> &timers() const { return m_timers; }
    // Returns null for all clocks except the first, so that only one window is shown
    const Ring *ringing(const AlarmClock *clock) const;

    void join(AlarmClock *clock);
    // Starts everything that is due and schedules the next check
    void check();

    // An ID of 0 adds a new alarm
    void saveAlarm(Alarm alarm);
    void removeAlarm(int id);
    void turnAlarm(int id, bool on);
    void runTimer(int seconds, const QString &name);
    void pauseTimer(int id);
    void resumeTimer(int id);
    void cancelTimer(int id);
    void stop();
    void snooze(int minutes);

    // Can be replaced in tests
    std::function<double()> now;
    std::function<bool(const QString &)> playSound;
    std::function<void()> stopSound;

Q_SIGNALS:
    void alarmsChanged();
    void timersChanged();
    void nowChanged();
    void ringingChanged();

private:
    void load();
    void save() const;
    void changed();
    void schedule();
    int newId() const;
    void stopAlarm(int id);
    void startSound();
    void repeatSound();
    void play();
    void silence();

    QList<AlarmClock *> m_clocks;
    QList<Alarm> m_alarms;
    QList<Countdown> m_timers;
    QList<Ring> m_ringing;
    // Set after the bars have been loaded
    bool m_ready = false;
    QTimer m_ticker;
    QTimer m_sound;
    QString m_soundFile;
};
