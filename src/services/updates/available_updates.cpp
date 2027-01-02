#include "services/updates/available_updates.h"

#include "services/common/shared.h"
#include "services/updates/skipped_versions.h"
#include "win/shell/shell.h"

namespace {

constexpr int SHORTEST_WINDOWS_INTERVAL = 1'800'000;
constexpr int SHORTEST_PACKAGE_INTERVAL = 600'000;
constexpr int LONGEST_INTERVAL = 604'800'000;

const QString WINDOWS = u"windows"_s;

} // namespace

AvailableUpdates::AvailableUpdates(QObject *parent)
    : QObject(parent)
{
    // Wait until QML has set all properties
    m_join.setSingleShot(true);
    m_join.setInterval(0);
    connect(&m_join, &QTimer::timeout, this, &AvailableUpdates::join);
    m_join.start();
    connect(&SkippedVersions::instance(), &SkippedVersions::changed, this, &AvailableUpdates::publish);
}

template<typename T>
bool AvailableUpdates::change(T &setting, const T &value)
{
    if (setting == value)
        return false;
    setting = value;
    emit settingsChanged();
    return true;
}

void AvailableUpdates::setWindowsUpdate(bool on)
{
    if (change(m_windowsUpdate, on))
        m_join.start();
}

void AvailableUpdates::setWinget(bool on)
{
    if (change(m_winget, on))
        m_join.start();
}

void AvailableUpdates::setScoop(bool on)
{
    if (change(m_scoop, on))
        m_join.start();
}

void AvailableUpdates::setWindowsInterval(int interval)
{
    if (change(m_windowsInterval, std::clamp(interval, SHORTEST_WINDOWS_INTERVAL, LONGEST_INTERVAL)))
        m_join.start();
}

void AvailableUpdates::setPackageInterval(int interval)
{
    if (change(m_packageInterval, std::clamp(interval, SHORTEST_PACKAGE_INTERVAL, LONGEST_INTERVAL)))
        m_join.start();
}

void AvailableUpdates::setExclude(const QStringList &words)
{
    QStringList wanted = words;
    // These words are part of every name
    wanted.removeIf([](const QString &word) { return word.trimmed().isEmpty(); });
    if (change(m_exclude, wanted))
        publish();
}

void AvailableUpdates::join()
{
    const auto isWanted = [this](const QString &id) {
        return id == WINDOWS ? m_windowsUpdate : id == "winget"_L1 ? m_winget : m_scoop;
    };
    QList<std::shared_ptr<UpdateSource>> sources;
    for (const updates::Tool &tool : updates::tools()) {
        if (isWanted(tool.id))
            sources.append(sharedFor<UpdateSource>(
                UpdateSource::Key{tool.id, tool.id == WINDOWS ? m_windowsInterval : m_packageInterval}));
    }
    for (const auto &source : std::as_const(m_sources))
        source->disconnect(this);
    m_sources = sources;
    for (const auto &source : std::as_const(m_sources))
        connect(source.get(), &UpdateSource::changed, this, &AvailableUpdates::publish);
    publish();
}

void AvailableUpdates::publish()
{
    const SkippedVersions &skipped = SkippedVersions::instance();
    Shown shown;
    for (const auto &source : std::as_const(m_sources)) {
        const QString id = source->tool().id;
        int count = 0;
        for (const updates::Update &update : source->found().updates) {
            const bool isExcluded = std::ranges::any_of(m_exclude, [&](const QString &word) {
                return update.name.contains(word, Qt::CaseInsensitive) || update.id.contains(word, Qt::CaseInsensitive);
            });
            if (isExcluded || skipped.contains(id, update))
                continue;
            QVariantMap entry = update.details;
            entry.insert({{u"source"_s, id},
                          {u"id"_s, update.id},
                          {u"name"_s, update.name},
                          {u"installedVersion"_s, update.installedVersion},
                          {u"availableVersion"_s, update.availableVersion}});
            shown.updates.append(entry);
            ++count;
        }
        shown.sources.append(QVariantMap{{u"id"_s, id},
                                         {u"name"_s, source->tool().name},
                                         {u"installed"_s, source->found().installed},
                                         {u"checking"_s, source->isChecking()},
                                         {u"installing"_s, source->isInstalling()},
                                         {u"error"_s, source->error()},
                                         {u"checked"_s, source->checked()},
                                         {u"count"_s, count}});
        shown.restartRequired |= source->found().restartRequired;
        shown.checking |= source->isChecking();
        if (!shown.checked.isValid() || source->checked() > shown.checked)
            shown.checked = source->checked();
    }
    for (auto entry = skipped.all().begin(); entry != skipped.all().end(); ++entry) {
        shown.skipped.append(QVariantMap{{u"source"_s, entry.key().first},
                                         {u"id"_s, entry.key().second},
                                         {u"name"_s, entry->name},
                                         {u"version"_s, entry->version}});
    }
    if (shown != m_shown) {
        m_shown = shown;
        emit updatesChanged();
    }
}

UpdateSource *AvailableUpdates::find(const QString &source) const
{
    const auto found = std::ranges::find_if(m_sources, [&](const auto &one) { return one->tool().id == source; });
    return found != m_sources.end() ? found->get() : nullptr;
}

void AvailableUpdates::check(const QString &source)
{
    for (const auto &one : QList(m_sources)) {
        if (source.isEmpty() || one->tool().id == source)
            one->check();
    }
}

void AvailableUpdates::install(const QString &source, const QStringList &ids)
{
    if (source == WINDOWS)
        win::shellOpen(u"ms-settings:windowsupdate"_s);
    else if (UpdateSource *const one = find(source))
        one->install(ids);
}

void AvailableUpdates::skip(const QString &source, const QString &id)
{
    const UpdateSource *const one = find(source);
    if (one == nullptr)
        return;
    const QList<updates::Update> updates = one->found().updates;
    const auto update = std::ranges::find(updates, id, &updates::Update::id);
    if (update != updates.end())
        SkippedVersions::instance().add(source, *update);
}

void AvailableUpdates::restore(const QString &source, const QString &id)
{
    SkippedVersions::instance().remove(source, id);
}
