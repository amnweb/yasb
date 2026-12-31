#include "services/power_plan/power_plans.h"

#include "core/background.h"
#include "win/system/power_scheme.h"

#include <QDebug>
#include <QUuid>
#include <QWinEventNotifier>

#include <powrprof.h>

namespace {

QString idOf(const GUID &guid)
{
    return QUuid(guid).toString(QUuid::WithoutBraces);
}

QString nameOf(const GUID &plan)
{
    DWORD size = 0;
    PowerReadFriendlyName(nullptr, &plan, nullptr, nullptr, nullptr, &size);
    QByteArray buffer(size, '\0');
    const DWORD result = PowerReadFriendlyName(nullptr, &plan, nullptr, nullptr,
                                               reinterpret_cast<UCHAR *>(buffer.data()), &size);
    if (result != ERROR_SUCCESS || size < sizeof(wchar_t))
        return idOf(plan);
    return QString::fromWCharArray(reinterpret_cast<const wchar_t *>(buffer.constData()));
}

} // namespace

PowerPlans::PowerPlans(QObject *parent)
    : QObject(parent)
{
    watch();
    refresh();
}

PowerPlans::Snapshot PowerPlans::read()
{
    Snapshot snapshot;
    for (ULONG index = 0;; ++index) {
        GUID plan;
        DWORD size = sizeof plan;
        const DWORD result = PowerEnumerate(nullptr, nullptr, nullptr, ACCESS_SCHEME, index,
                                            reinterpret_cast<UCHAR *>(&plan), &size);
        if (result == ERROR_NO_MORE_ITEMS)
            break;
        if (result != ERROR_SUCCESS)
            throw background::Failure{u"Could not read Windows power plans. "_s + win::errorText(result)};
        snapshot.plans.append(QVariantMap{{u"id"_s, idOf(plan)}, {u"name"_s, nameOf(plan)}});
    }
    snapshot.activeId = idOf(win::power::activeScheme());
    return snapshot;
}

void PowerPlans::ask(const QString &plan)
{
    m_loading = true;
    m_error.clear();
    emit changed();
    background::run(
        this,
        [plan] {
            if (!plan.isEmpty()) {
                const GUID guid = QUuid(plan);
                if (const DWORD result = PowerSetActiveScheme(nullptr, &guid); result != ERROR_SUCCESS)
                    throw background::Failure{u"Could not change the power plan. "_s + win::errorText(result)};
            }
            return read();
        },
        [this, plan](const Snapshot &snapshot, const QString &error) { receive(snapshot, error, plan); },
        plan.isEmpty() ? u"Could not read Windows power plans."_s : u"Could not change the power plan."_s);
}

void PowerPlans::refresh()
{
    if (m_loading)
        m_refreshPending = true;
    else
        ask({});
}

void PowerPlans::selectPlan(const QString &id)
{
    if (m_loading) {
        // The plan was selected while the plans were being read, for example right after the popup was opened
        m_chosen = id;
        return;
    }
    const bool known = std::any_of(m_plans.cbegin(), m_plans.cend(),
                                   [&](const QVariant &plan) { return plan.toMap().value(u"id"_s) == id; });
    if (known && id != m_activeId)
        ask(id);
}

void PowerPlans::receive(const Snapshot &snapshot, const QString &error, const QString &requested)
{
    m_loading = false;
    m_error = error;
    const bool newPlans = error.isEmpty() && snapshot.plans != m_plans;
    if (error.isEmpty()) {
        m_plans = snapshot.plans;
        m_activeId = snapshot.activeId;
        if (!requested.isEmpty() && m_activeId != requested)
            m_error = u"Windows did not activate the selected power plan."_s;
    }
    const bool pending = std::exchange(m_refreshPending, false);
    const QString chosen = std::exchange(m_chosen, QString());
    if (newPlans)
        emit plansChanged();
    emit changed();
    if (!chosen.isEmpty())
        selectPlan(chosen);
    // Selecting a plan also reads the plans again
    if (pending && !m_loading)
        refresh();
}

void PowerPlans::watch()
{
    HKEY key = nullptr;
    const LSTATUS status = RegOpenKeyExW(
        HKEY_LOCAL_MACHINE, LR"(SYSTEM\CurrentControlSet\Control\Power\User\PowerSchemes)", 0, KEY_NOTIFY, &key);
    if (status != ERROR_SUCCESS) {
        qWarning().noquote() << "Could not watch Windows power plans:" << win::errorText(DWORD(status));
        return;
    }
    const HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const auto arm = [key, event] {
        RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_CHANGE_NAME, event, TRUE);
    };
    auto *notifier = new QWinEventNotifier(event, this);
    connect(notifier, &QWinEventNotifier::activated, this, [this, arm] {
        arm();
        refresh();
    });
    connect(this, &QObject::destroyed, [key, event] {
        RegCloseKey(key);
        CloseHandle(event);
    });
    arm();
}
