#include "services/battery/battery_history.h"

#include "core/background.h"
#include "icons/icon_service.h"
#include "services/battery/battery_records.h"

#include <QCoreApplication>

namespace {

constexpr int MOST_HOURS = 7 * 24;

// Caches the last results, which are shown while new ones are loaded. The BatteryHistory of a popup is destroyed when
// the popup closes.
QHash<QString, QVariantList> &answers()
{
    static QHash<QString, QVariantList> answers;
    return answers;
}

} // namespace

BatteryHistory::BatteryHistory(QObject *parent)
    : QObject(parent)
{
    connect(&IconService::instance(), &IconService::changed, this, &BatteryHistory::iconsChanged);
    m_start.setSingleShot(true);
    connect(&m_start, &QTimer::timeout, this, &BatteryHistory::read);
    m_start.start(0);
}

void BatteryHistory::setHours(int hours)
{
    hours = std::clamp(hours, 1, MOST_HOURS);
    if (hours == m_hours)
        return;
    m_hours = hours;
    emit hoursChanged();
    m_start.start(0);
}

void BatteryHistory::setIncludePluggedIn(bool include)
{
    if (include == m_includePluggedIn)
        return;
    m_includePluggedIn = include;
    emit includePluggedInChanged();
    m_start.start(0);
}

int BatteryHistory::iconRevision() const
{
    return IconService::instance().revision();
}

void BatteryHistory::refresh()
{
    if (m_pending == 0)
        read();
}

void BatteryHistory::read()
{
    ++m_request;
    m_pending = 2;
    m_error.clear();
    emit stateChanged();
    // Load these separately, because reading the apps takes longer and the chart can already be shown
    ask(
        u"levels %1"_s.arg(m_hours), [hours = m_hours] { return battery::readLevels(hours); },
        &BatteryHistory::showLevels);
    ask(
        u"apps %1 %2"_s.arg(m_hours).arg(m_includePluggedIn),
        [hours = m_hours, include = m_includePluggedIn] { return battery::readApps(hours, include); },
        &BatteryHistory::showApps);
}

void BatteryHistory::ask(const QString &question, const std::function<QVariantList()> &read,
                         void (BatteryHistory::*show)(const QVariantList &))
{
    if (const auto last = answers().constFind(question); last != answers().cend())
        (this->*show)(*last);
    background::run(
        qApp, read,
        [self = QPointer(this), request = m_request, question, show](const QVariantList &answer, const QString &error) {
            // Also cache the result if the popup has been closed in the meantime
            if (error.isEmpty())
                answers().insert(question, answer);
            if (self == nullptr || request != self->m_request)
                return;
            --self->m_pending;
            if (error.isEmpty())
                (self->*show)(answer);
            else
                self->m_error = error;
            emit self->stateChanged();
        },
        u"Could not read the battery history."_s);
}

void BatteryHistory::showLevels(const QVariantList &levels)
{
    if (levels == m_levels)
        return;
    m_levels = levels;
    emit levelsChanged();
}

void BatteryHistory::showApps(const QVariantList &apps)
{
    if (apps == m_apps)
        return;
    m_apps = apps;
    emit appsChanged();
}
