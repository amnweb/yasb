#include "services/clock/alarm_clock.h"

#include "services/clock/alarms.h"

AlarmClock::AlarmClock(QObject *parent)
    : QObject(parent)
{
    AlarmService &service = AlarmService::instance();
    connect(&service, &AlarmService::alarmsChanged, this, &AlarmClock::alarmsChanged);
    connect(&service, &AlarmService::timersChanged, this, &AlarmClock::timersChanged);
    connect(&service, &AlarmService::nowChanged, this, &AlarmClock::nowChanged);
    connect(&service, &AlarmService::ringingChanged, this, &AlarmClock::ringingChanged);
    service.join(this);
}

QVariantList AlarmClock::alarms() const
{
    QList<Alarm> alarms = AlarmService::instance().alarms();
    std::ranges::stable_sort(alarms, {}, [](const Alarm &alarm) { return alarm.hour * 60 + alarm.minute; });
    QVariantList rows;
    for (const Alarm &alarm : std::as_const(alarms))
        rows.append(QVariantMap{
            {u"id"_s, alarm.id},
            {u"hour"_s, alarm.hour},
            {u"minute"_s, alarm.minute},
            {u"days"_s, QVariantList(alarm.days.begin(), alarm.days.end())},
            {u"name"_s, alarm.name},
            {u"on"_s, alarm.on},
            {u"snoozedUntil"_s, alarm.snoozedUntil * 1000},
        });
    return rows;
}

QVariant AlarmClock::ringing() const
{
    const Ring *ring = AlarmService::instance().ringing(this);
    if (ring == nullptr)
        return QVariant::fromValue(nullptr);
    return QVariantMap{
        {u"id"_s, ring->id},
        {u"kind"_s, ring->isTimer ? u"timer"_s : u"alarm"_s},
        {u"name"_s, ring->name},
        {u"at"_s, ring->at * 1000},
        {u"duration"_s, ring->duration},
    };
}

QVariantList AlarmClock::timers() const
{
    QList<Countdown> timers = AlarmService::instance().timers();
    std::ranges::stable_sort(timers, {}, [](const Countdown &timer) {
        return timer.endsAt > 0 ? timer.endsAt : std::numeric_limits<double>::infinity();
    });
    QVariantList rows;
    for (const Countdown &timer : std::as_const(timers))
        rows.append(QVariantMap{
            {u"id"_s, timer.id},
            {u"name"_s, timer.name},
            {u"duration"_s, timer.duration},
            {u"endsAt"_s, timer.endsAt * 1000},
            {u"paused"_s, timer.paused},
        });
    return rows;
}

double AlarmClock::now() const
{
    return AlarmService::instance().now() * 1000;
}

void AlarmClock::setSoundFile(const QString &file)
{
    m_soundFile = file;
    emit settingsChanged();
}

void AlarmClock::setSoundSeconds(int seconds)
{
    m_soundSeconds = seconds;
    emit settingsChanged();
}

void AlarmClock::setSoundInterval(int interval)
{
    m_soundInterval = std::max(interval, 500);
    emit settingsChanged();
}

void AlarmClock::saveAlarm(int id, int hour, int minute, const QVariantList &days, const QString &name)
{
    Alarm alarm{.id = id, .hour = hour, .minute = minute, .name = name};
    for (const QVariant &day : days)
        alarm.days.append(day.toInt());
    std::ranges::sort(alarm.days);
    AlarmService::instance().saveAlarm(alarm);
}

void AlarmClock::removeAlarm(int id)
{
    AlarmService::instance().removeAlarm(id);
}

void AlarmClock::turnAlarm(int id, bool on)
{
    AlarmService::instance().turnAlarm(id, on);
}

void AlarmClock::runTimer(int seconds, const QString &name)
{
    if (seconds > 0)
        AlarmService::instance().runTimer(seconds, name);
}

void AlarmClock::pauseTimer(int id)
{
    AlarmService::instance().pauseTimer(id);
}

void AlarmClock::resumeTimer(int id)
{
    AlarmService::instance().resumeTimer(id);
}

void AlarmClock::cancelTimer(int id)
{
    AlarmService::instance().cancelTimer(id);
}

void AlarmClock::stop()
{
    AlarmService::instance().stop();
}

void AlarmClock::snooze(int minutes)
{
    AlarmService::instance().snooze(minutes);
}
