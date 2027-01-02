#include "app/addon_updates.h"

#include "addons/addon_settings.h"
#include "core/json_file.h"
#include "core/paths.h"
#include "win/shell/shell.h"
#include "win/shell/toast.h"

#include <QDateTime>
#include <QFileInfo>

using namespace std::chrono_literals;

namespace {

constexpr auto FIRST_CHECK = 1min;
constexpr auto CHECK_EVERY = 1h;
constexpr auto LEAST_BETWEEN = 55min;

QString stateFile()
{
    return paths::appData(u"addons/update_check.json"_s);
}

} // namespace

AddonUpdates::AddonUpdates(QObject *parent)
    : AddonUpdates([] { return std::make_shared<addons::Installer>(); },
                   [](const QString &title, const QString &message) {
                       win::showToast({title, message, u"addons"_s, u"View updates"_s});
                   },
                   parent)
{
    win::onToast(u"addons"_s, this, [] {
        const QString program = paths::programDir() + u"/yasb_addons.exe"_s;
        if (QFileInfo::exists(program))
            win::shellOpen(program, u"--installed"_s);
        else
            qWarning().noquote() << "YASB Addons is not at" << program;
    });
    m_timer.start(CHECK_EVERY);
    QTimer::singleShot(FIRST_CHECK, this, &AddonUpdates::check);
}

AddonUpdates::AddonUpdates(MakeInstaller makeInstaller, Tell tell, QObject *parent)
    : QObject(parent)
    , m_makeInstaller(std::move(makeInstaller))
    , m_tell(std::move(tell))
{
    connect(&m_timer, &QTimer::timeout, this, &AddonUpdates::check);
}

void AddonUpdates::check()
{
    if (m_checking || !addons::Settings::load().checkUpdates)
        return;
    const double checked = readJson(stateFile())[u"checked"_s].toDouble();
    if (double(QDateTime::currentSecsSinceEpoch()) - checked < double(std::chrono::seconds(LEAST_BETWEEN).count()))
        return;
    m_checking = true;
    background::run(
        this,
        [make = m_makeInstaller] {
            const auto installer = make();
            return find(*installer);
        },
        [this](const QList<AddonUpdate> &updates, const QString &failure) {
            m_checking = false;
            // Keep the updates that were already reported. The next check tries again.
            if (failure.isEmpty())
                found(updates);
            else
                qInfo().noquote() << "Could not check for addon updates:" << failure;
        },
        u"the check failed"_s);
}

QList<AddonUpdate> AddonUpdates::find(addons::Installer &installer)
{
    const QList<addons::Installed> installed = addons::installed();
    // Load the repository once first. If it can't be reached, the whole check fails instead of every single addon.
    if (!installed.isEmpty())
        installer.repository().index();
    QList<AddonUpdate> updates;
    for (const addons::Installed &addon : installed) {
        const auto manifest = addons::manifestIn(addon.folder);
        if (!manifest)
            continue;
        try {
            if (const int version = installer.newer(addon.folder, *manifest).version; version != 0)
                updates.append({addon.id, addons::titleOf(addon.folder, manifest), version});
        } catch (const background::Failure &failure) {
            qInfo().noquote() << u"Could not check %1 for an update: %2"_s.arg(addon.id, failure.text);
        }
    }
    return updates;
}

std::pair<QString, QString> AddonUpdates::textFor(const QList<AddonUpdate> &updates)
{
    const qsizetype count = updates.size();
    if (count == 1)
        return {u"Addon update available"_s,
                u"Version %1 of %2 is ready to install."_s.arg(updates[0].version).arg(updates[0].title)};
    // "a, b and 3 more" or "a, b and c"
    const qsizetype named = count > 3 ? 2 : count - 1;
    QStringList names;
    for (const AddonUpdate &update : updates.first(named))
        names.append(update.title);
    const QString rest = count > 3 ? u"%1 more"_s.arg(count - named) : updates.last().title;
    return {u"%1 addon updates available"_s.arg(count),
            u"%1 and %2 have updates ready to install."_s.arg(names.join(u", "_s), rest)};
}

void AddonUpdates::found(const QList<AddonUpdate> &updates)
{
    const QJsonObject told = readJson(stateFile())[u"told"_s].toObject();
    QList<AddonUpdate> fresh;
    QJsonObject all;
    for (const AddonUpdate &update : updates) {
        all[update.id] = update.version;
        if (told[update.id].toInt() != update.version)
            fresh.append(update);
    }
    writeJson(stateFile(), QJsonObject{{u"checked"_s, QDateTime::currentSecsSinceEpoch()}, {u"told"_s, all}});
    if (!fresh.isEmpty()) {
        const auto [title, message] = textFor(fresh);
        m_tell(title, message);
    }
}
