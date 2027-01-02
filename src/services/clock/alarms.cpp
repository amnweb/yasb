#include "services/clock/alarms.h"

#include "core/json_file.h"
#include "services/clock/alarm_clock.h"
#include "services/notifications/notifier.h"

#include <QCoreApplication>
#include <QDateTime>

#include <cmath>

namespace {

// In seconds. Alarms that are later than this, for example because the PC was off, don't ring.
constexpr double TOO_LATE = 60;

QString file()
{
    return paths::appData(u"services/clock/alarms.json"_s);
}

QDateTime localTime(double seconds)
{
    return QDateTime::fromMSecsSinceEpoch(qint64(seconds * 1000));
}

QJsonObject toJson(const Alarm &alarm)
{
    QJsonArray days;
    for (const int day : alarm.days)
        days.append(day);
    return {{u"id"_s, alarm.id},         {u"hour"_s, alarm.hour},
            {u"minute"_s, alarm.minute}, {u"days"_s, days},
            {u"name"_s, alarm.name},     {u"on"_s, alarm.on},
            {u"after"_s, alarm.after},   {u"snoozed_until"_s, alarm.snoozedUntil}};
}

QJsonObject toJson(const Countdown &timer)
{
    return {{u"id"_s, timer.id},
            {u"name"_s, timer.name},
            {u"duration"_s, timer.duration},
            {u"ends_at"_s, timer.endsAt},
            {u"paused"_s, timer.paused}};
}

QJsonObject toJson(const Ring &ring)
{
    return {{u"id"_s, ring.id},
            {u"kind"_s, ring.isTimer ? u"timer"_s : u"alarm"_s},
            {u"name"_s, ring.name},
            {u"at"_s, ring.at},
            {u"duration"_s, ring.duration},
            {u"sound_until"_s, ring.soundUntil}};
}

template<typename Item>
QJsonArray toJson(const QList<Item> &items)
{
    QJsonArray array;
    for (const Item &item : items)
        array.append(toJson(item));
    return array;
}

} // namespace

double Alarm::nextRing(double time) const
{
    const QDate today = localTime(time).date();
    for (int offset = 0; offset < 8; ++offset) {
        const QDate day = today.addDays(offset);
        const double at = double(QDateTime(day, QTime(hour, minute)).toMSecsSinceEpoch()) / 1000;
        if (at > time && (days.isEmpty() || days.contains(day.dayOfWeek() - 1)))
            return at;
    }
    return std::numeric_limits<double>::infinity();
}

double Alarm::lastTime(double now) const
{
    const QDate today = localTime(now).date();
    const double at = double(QDateTime(today, QTime(hour, minute)).toMSecsSinceEpoch()) / 1000;
    return at <= now ? at : double(QDateTime(today.addDays(-1), QTime(hour, minute)).toMSecsSinceEpoch()) / 1000;
}

AlarmService &AlarmService::instance()
{
    static QPointer<AlarmService> service;
    if (service == nullptr)
        service = new AlarmService(qApp);
    return *service;
}

AlarmService::AlarmService(QObject *parent)
    : QObject(parent)
    , now([] { return double(QDateTime::currentMSecsSinceEpoch()) / 1000; })
    , playSound(Notifier::play)
    , stopSound([] { Notifier().stopSound(); })
{
    m_ticker.setSingleShot(true);
    m_ticker.setTimerType(Qt::PreciseTimer);
    connect(&m_ticker, &QTimer::timeout, this, &AlarmService::check);
    connect(&m_sound, &QTimer::timeout, this, &AlarmService::play);
    load();
}

void AlarmService::load()
{
    const QJsonObject data = readJson(file());
    for (const QJsonValue &item : data[u"alarms"].toArray()) {
        Alarm alarm{.id = item[u"id"].toInt(),
                    .hour = item[u"hour"].toInt(),
                    .minute = item[u"minute"].toInt(),
                    .name = item[u"name"].toString(),
                    .on = item[u"on"].toBool(),
                    .after = item[u"after"].toDouble(),
                    .snoozedUntil = item[u"snoozed_until"].toDouble()};
        for (const QJsonValue &day : item[u"days"].toArray())
            alarm.days.append(day.toInt());
        m_alarms.append(alarm);
    }
    for (const QJsonValue &item : data[u"timers"].toArray())
        m_timers.append({item[u"id"].toInt(), item[u"name"].toString(), item[u"duration"].toInt(),
                         item[u"ends_at"].toDouble(), item[u"paused"].toInt()});
    for (const QJsonValue &item : data[u"ringing"].toArray())
        m_ringing.append({item[u"id"].toInt(), item[u"kind"].toString() == u"timer"_s, item[u"name"].toString(),
                          item[u"at"].toDouble(), item[u"duration"].toInt(), item[u"sound_until"].toDouble()});
}

void AlarmService::save() const
{
    writeJson(file(),
              {{u"alarms"_s, toJson(m_alarms)}, {u"timers"_s, toJson(m_timers)}, {u"ringing"_s, toJson(m_ringing)}});
}

const Ring *AlarmService::ringing(const AlarmClock *clock) const
{
    return m_ready && !m_ringing.isEmpty() && m_clocks.value(0) == clock ? &m_ringing.first() : nullptr;
}

void AlarmService::join(AlarmClock *clock)
{
    m_clocks.append(clock);
    connect(clock, &QObject::destroyed, this, [this, clock] {
        // The destructor of AlarmClock has already run, but the connections of the QObject still exist
        disconnect(clock);
        m_clocks.removeOne(clock);
        if (!m_clocks.isEmpty()) {
            // The next clock takes over the window of the ringing alarm
            emit ringingChanged();
            return;
        }
        m_ready = false;
        m_ticker.stop();
        if (!m_ringing.isEmpty())
            silence();
    });
    // Wait until QML has set the properties of the clock
    m_ticker.start(0);
}

void AlarmService::check()
{
    const double time = now();
    QList<Ring> rings;
    bool different = false;
    for (Alarm &alarm : m_alarms) {
        if (!alarm.on || (alarm.snoozedUntil > 0 ? alarm.snoozedUntil : alarm.nextRing(alarm.after)) > time)
            continue;
        // If the PC was asleep for days, the alarm of today can still be on time
        const double latest = alarm.nextRing(std::max(alarm.after, time - TOO_LATE));
        if (latest <= time || time - alarm.snoozedUntil < TOO_LATE)
            rings.append({.id = alarm.id, .name = alarm.name, .at = alarm.lastTime(time)});
        alarm.on = !alarm.days.isEmpty();
        alarm.after = time;
        alarm.snoozedUntil = 0;
        different = true;
    }
    for (const Countdown &timer : std::as_const(m_timers)) {
        if (timer.endsAt > 0 && timer.endsAt <= time && time - timer.endsAt < TOO_LATE)
            rings.append({timer.id, true, timer.name, timer.endsAt, timer.duration, 0});
    }
    if (m_timers.removeIf([time](const Countdown &timer) { return timer.endsAt > 0 && timer.endsAt <= time; }) > 0)
        different = true;

    const bool newBars = !std::exchange(m_ready, true);
    if (!rings.isEmpty()) {
        // If the same alarm is still waiting, replace it with the new one
        m_ringing.removeIf([&](const Ring &waiting) {
            return !waiting.isTimer && std::ranges::any_of(rings, [&](const Ring &ring) {
                return !ring.isTimer && ring.id == waiting.id;
            });
        });
        m_ringing.append(rings);
        startSound();
    } else if (newBars && !m_ringing.isEmpty() && time < m_ringing.first().soundUntil) {
        repeatSound();
    }
    if (different) {
        save();
        emit alarmsChanged();
        emit timersChanged();
    }
    emit nowChanged();
    if (!rings.isEmpty() || newBars)
        emit ringingChanged();
    schedule();
}

void AlarmService::schedule()
{
    // Check every second for timers and every minute for alarms
    m_ticker.stop();
    if (m_clocks.isEmpty())
        return;
    const double time = now();
    double wait = std::numeric_limits<double>::infinity();
    for (const Alarm &alarm : std::as_const(m_alarms)) {
        if (alarm.on)
            wait = std::min(wait, 60 - std::fmod(time, 60));
        if (alarm.on && alarm.snoozedUntil > 0)
            wait = std::min(wait, alarm.snoozedUntil - time);
    }
    for (const Countdown &timer : std::as_const(m_timers)) {
        if (timer.endsAt <= 0)
            continue;
        const double left = std::fmod(timer.endsAt - time, 1);
        wait = std::min(wait, left > 0 ? left : 1);
    }
    if (std::isfinite(wait))
        m_ticker.start(std::max(1, int(std::ceil(wait * 1000))));
}

void AlarmService::changed()
{
    save();
    emit alarmsChanged();
    emit timersChanged();
    emit nowChanged();
    schedule();
}

int AlarmService::newId() const
{
    int highest = 0;
    for (const Alarm &alarm : m_alarms)
        highest = std::max(highest, alarm.id);
    for (const Countdown &timer : m_timers)
        highest = std::max(highest, timer.id);
    return highest + 1;
}

void AlarmService::saveAlarm(Alarm alarm)
{
    m_alarms.removeIf([&](const Alarm &other) { return other.id == alarm.id; });
    if (alarm.id == 0)
        alarm.id = newId();
    alarm.after = now();
    m_alarms.append(alarm);
    changed();
}

void AlarmService::removeAlarm(int id)
{
    m_alarms.removeIf([id](const Alarm &alarm) { return alarm.id == id; });
    stopAlarm(id);
    changed();
}

void AlarmService::turnAlarm(int id, bool on)
{
    for (Alarm &alarm : m_alarms) {
        if (alarm.id == id) {
            alarm.on = on;
            alarm.after = now();
            alarm.snoozedUntil = 0;
        }
    }
    if (!on)
        stopAlarm(id);
    changed();
}

void AlarmService::runTimer(int seconds, const QString &name)
{
    m_timers.append({newId(), name, seconds, now() + seconds, 0});
    changed();
}

void AlarmService::pauseTimer(int id)
{
    for (Countdown &timer : m_timers) {
        if (timer.id == id && timer.endsAt > 0) {
            timer.paused = std::max(1, int(std::ceil(timer.endsAt - now())));
            timer.endsAt = 0;
        }
    }
    changed();
}

void AlarmService::resumeTimer(int id)
{
    for (Countdown &timer : m_timers) {
        if (timer.id == id && timer.paused > 0) {
            timer.endsAt = now() + timer.paused;
            timer.paused = 0;
        }
    }
    changed();
}

void AlarmService::cancelTimer(int id)
{
    m_timers.removeIf([id](const Countdown &timer) { return timer.id == id; });
    changed();
}

void AlarmService::stop()
{
    if (m_ringing.isEmpty())
        return;
    m_ringing.removeFirst();
    silence();
    emit ringingChanged();
    if (!m_ringing.isEmpty())
        startSound();
    save();
}

void AlarmService::stopAlarm(int id)
{
    const auto ring = std::ranges::find_if(m_ringing,
                                           [id](const Ring &other) { return !other.isTimer && other.id == id; });
    if (ring == m_ringing.end())
        return;
    if (ring == m_ringing.begin())
        stop();
    else
        m_ringing.erase(ring);
}

void AlarmService::snooze(int minutes)
{
    if (m_ringing.isEmpty())
        return;
    const Ring ring = m_ringing.first();
    if (ring.isTimer) {
        runTimer(minutes * 60, ring.name);
    } else {
        for (Alarm &alarm : m_alarms) {
            if (alarm.id == ring.id) {
                alarm.on = true;
                alarm.snoozedUntil = now() + minutes * 60;
            }
        }
        changed();
    }
    stop();
}

void AlarmService::startSound()
{
    // The sound settings belong to a clock widget, so without one there is nothing to play
    if (m_clocks.isEmpty())
        return;
    m_ringing.first().soundUntil = now() + m_clocks.first()->soundSeconds();
    repeatSound();
}

void AlarmService::repeatSound()
{
    if (m_clocks.isEmpty())
        return;
    m_soundFile = m_clocks.first()->soundFile();
    m_sound.start(m_clocks.first()->soundInterval());
    play();
}

void AlarmService::play()
{
    if (m_ringing.isEmpty() || now() >= m_ringing.first().soundUntil) {
        m_sound.stop();
    } else if (!playSound(m_soundFile) && !m_soundFile.isEmpty()) {
        m_soundFile.clear();
        playSound(m_soundFile);
    }
}

void AlarmService::silence()
{
    m_sound.stop();
    stopSound();
}
