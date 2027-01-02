#include "services/battery/battery.h"

#include "services/common/numbers.h"

namespace {

template<typename T>
QVariant orNull(const std::optional<T> &value)
{
    return value ? QVariant::fromValue(*value) : QVariant::fromValue(nullptr);
}

} // namespace

BatteryMonitor::BatteryMonitor(QObject *parent)
    : QObject(parent)
    , m_data(toMap({}))
{
    m_timer.setInterval(5000);
    connect(&m_timer, &QTimer::timeout, this, &BatteryMonitor::refresh);
    // Wait until QML has set updateInterval
    QTimer::singleShot(0, this, [this] {
        refresh();
        m_timer.start();
    });
}

void BatteryMonitor::setUpdateInterval(int interval)
{
    interval = std::clamp(interval, 1000, 60'000);
    if (interval == m_timer.interval())
        return;
    m_timer.setInterval(interval);
    emit updateIntervalChanged();
}

void BatteryMonitor::refresh()
{
    const auto status = readBattery();
    const QVariantMap data = toMap(status.value_or(BatteryStatus()));
    if (status.has_value() == m_available && data == m_data)
        return;
    m_available = status.has_value();
    m_data = data;
    emit dataChanged();
}

QVariantMap BatteryMonitor::toMap(const BatteryStatus &status)
{
    // Windows has no estimate while the PC is plugged in and for a short time after it was unplugged
    const bool unknown = !status.timeRemaining;
    const int seconds = status.timeRemaining.value_or(status.pluggedIn ? -2 : -1);
    std::optional<double> health;
    if (status.fullCapacity.value_or(0) > 0 && status.designedCapacity.value_or(0) > 0)
        health = rounded(double(*status.fullCapacity) / *status.designedCapacity * 100);
    return {
        {u"percent"_s, status.charge},
        {u"charging"_s, status.charging},
        {u"pluggedIn"_s, status.pluggedIn},
        {u"timeRemaining"_s, seconds},
        {u"timeUnlimited"_s, unknown && status.pluggedIn},
        {u"timeUnknown"_s, unknown && !status.pluggedIn},
        {u"timeText"_s,
         unknown
             ? QString()
             : u"%1:%2:%3"_s.arg(seconds / 3600).arg(seconds / 60 % 60, 2, 10, u'0').arg(seconds % 60, 2, 10, u'0')},
        {u"timeNatural"_s, unknown ? QString() : inWords(seconds)},
        {u"rate"_s, orNull(status.rate)},
        {u"voltage"_s, orNull(status.voltage)},
        {u"capacity"_s, orNull(status.capacity)},
        {u"fullCapacity"_s, orNull(status.fullCapacity)},
        {u"designedCapacity"_s, orNull(status.designedCapacity)},
        {u"temperature"_s, orNull(status.temperature)},
        {u"cycleCount"_s, orNull(status.cycleCount)},
        {u"health"_s, orNull(health)},
        {u"chemistry"_s, status.chemistry.isEmpty() ? QVariant::fromValue(nullptr) : QVariant(status.chemistry)},
    };
}

QString BatteryMonitor::inWords(int seconds)
{
    const auto count = [](double amount, const QString &one, const QString &unit) {
        const int number = qRound(amount);
        return number == 1 ? one : u"%1 %2s"_s.arg(number).arg(unit);
    };
    if (seconds <= 0)
        return u"a moment"_s;
    if (seconds < 60)
        return count(seconds, u"a second"_s, u"second"_s);
    if (seconds < 59.5 * 60)
        return count(seconds / 60.0, u"a minute"_s, u"minute"_s);
    if (seconds < 23.5 * 3600)
        return count(seconds / 3600.0, u"an hour"_s, u"hour"_s);
    return count(std::max(1.0, std::floor(seconds / 86400.0)), u"a day"_s, u"day"_s);
}
