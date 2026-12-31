#include "services/systray/systray_model.h"

#include "core/json_file.h"
#include "win/system/process.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QScreen>

namespace {

const QUuid VOLUME(u"7820ae73-23e3-4229-82c1-e41cb67d5b9c"_s);
const QUuid NETWORK(u"7820ae74-23e3-4229-82c1-e41cb67d5b9c"_s);
const QUuid BATTERY(u"7820ae75-23e3-4229-82c1-e41cb67d5b9c"_s);

// Combines updates, because many icons arrive at once at the start and after a refresh
constexpr int PUBLISH_DELAY = 16;

// The name doesn't change if Windows gives the monitors new numbers
QString stateFile(const QString &screenName)
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    const auto found = std::ranges::find(screens, screenName, &QScreen::name);
    const QScreen *screen = found != screens.end() ? *found : QGuiApplication::primaryScreen();
    QString name = screen != nullptr ? screen->manufacturer() + screen->name() + screen->serialNumber() : QString();
    static const QRegularExpression others(uR"(\W+)"_s, QRegularExpression::UseUnicodePropertiesOption);
    return paths::appData(u"services/systray/%1.json"_s.arg(name.toUpper().remove(others)));
}

} // namespace

SystrayModel::SystrayModel(QObject *parent)
    : QObject(parent)
    , m_menu(this)
{
    connect(&m_menu, &TrayMenu::openChanged, this, &SystrayModel::menuOpenChanged);
    // Wait until QML has set the settings
    m_start.setSingleShot(true);
    m_start.setInterval(0);
    connect(&m_start, &QTimer::timeout, this, &SystrayModel::start);
    m_start.start();
    m_publish.setSingleShot(true);
    m_publish.setInterval(PUBLISH_DELAY);
    connect(&m_publish, &QTimer::timeout, this, &SystrayModel::publish);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &SystrayModel::save);
}

void SystrayModel::setScreenName(const QString &name)
{
    if (name == m_screenName)
        return;
    m_screenName = name;
    emit settingsChanged();
    m_start.start();
}

void SystrayModel::start()
{
    if (m_tray == nullptr) {
        m_tray = TrayIcons::instance(m_useHook);
        connect(m_tray, &TrayIcons::changed, this, [this](int id) {
            if (!m_pinned.contains(id) && !m_unpinned.contains(id))
                place(*m_tray->find(id));
            m_publish.start();
        });
        connect(m_tray, &TrayIcons::removed, this, [this](int id) {
            m_pinned.removeAll(id);
            m_unpinned.removeAll(id);
            m_publish.start();
        });
    }
    load();
    m_pinned.clear();
    m_unpinned.clear();
    for (const TrayIcon &icon : m_tray->icons())
        place(icon);
    publish();
}

void SystrayModel::place(const TrayIcon &icon)
{
    // If there is no saved entry for this icon, use the one for its program
    const QString key = m_saved.contains(icon.key()) ? icon.key() : icon.data.program;
    const State state = m_saved.value(key, {false, int(m_saved.size())});
    QList<int> &ids = state.pinned ? m_pinned : m_unpinned;
    const auto next = std::ranges::find_if(ids, [&](int id) {
        const TrayIcon *other = m_tray->find(id);
        return other != nullptr && savedIndex(*other) > state.index;
    });
    ids.insert(next, icon.id);
}

int SystrayModel::savedIndex(const TrayIcon &icon) const
{
    return m_saved.value(icon.key(), {false, int(m_saved.size())}).index;
}

bool SystrayModel::shows(const TrayIcon &icon) const
{
    const QUuid &guid = icon.data.guid;
    if ((guid == BATTERY && !m_showBattery) || (guid == VOLUME && !m_showVolume) || (guid == NETWORK && !m_showNetwork))
        return false;
    return !icon.isHidden() && !m_hideIcons.contains(icon.process(), Qt::CaseInsensitive);
}

QList<TrayIcon> SystrayModel::shown(const QList<int> &ids) const
{
    QList<TrayIcon> icons;
    for (const int id : ids) {
        if (const TrayIcon *icon = m_tray != nullptr ? m_tray->find(id) : nullptr; icon != nullptr && shows(*icon))
            icons.append(*icon);
    }
    return icons;
}

void SystrayModel::publish()
{
    m_publish.stop();
    const auto entries = [this](const QList<int> &ids) {
        QList<IconList::Icon> entries;
        for (const TrayIcon &icon : shown(ids))
            entries.append({icon.id, icon.tip(), icon.url()});
        return entries;
    };
    m_pinnedIcons.update(entries(m_pinned));
    m_unpinnedIcons.update(entries(m_unpinned));
}

void SystrayModel::click(int iconId, int button)
{
    if (const TrayIcon *icon = m_tray != nullptr ? m_tray->find(iconId) : nullptr) {
        expectMenu(*icon);
        icon->click(Qt::MouseButton(button));
    }
}

void SystrayModel::doubleClick(int iconId)
{
    if (const TrayIcon *icon = m_tray != nullptr ? m_tray->find(iconId) : nullptr) {
        expectMenu(*icon);
        icon->doubleClick();
    }
}

void SystrayModel::expectMenu(const TrayIcon &icon)
{
    if (m_unpinned.contains(icon.id))
        m_menu.expect(win::windowProcess(icon.data.window));
}

void SystrayModel::togglePinned(int iconId)
{
    moveIcon(iconId, !m_pinned.contains(iconId), -1);
}

void SystrayModel::moveIcon(int iconId, bool pinned, int index)
{
    if (!m_pinned.contains(iconId) && !m_unpinned.contains(iconId))
        return;
    QList<int> &ids = pinned ? m_pinned : m_unpinned;
    const QList<TrayIcon> icons = shown(ids);
    const int before = index >= 0 && index < icons.size() ? icons[index].id : 0;
    if (before == iconId)
        return;
    m_pinned.removeAll(iconId);
    m_unpinned.removeAll(iconId);
    ids.insert(before != 0 ? ids.indexOf(before) : ids.size(), iconId);
    publish();
    save();
}

void SystrayModel::refresh()
{
    TrayIcons::askApps();
}

void SystrayModel::load()
{
    m_file = stateFile(m_screenName);
    m_saved.clear();
    const QJsonObject saved = readJson(m_file);
    for (auto entry = saved.begin(); entry != saved.end(); ++entry) {
        const QJsonObject state = entry->toObject();
        m_saved.insert(entry.key(), {state[u"is_pinned"_s].toBool(), state[u"index"_s].toInt()});
    }
}

void SystrayModel::save()
{
    if (m_tray == nullptr)
        return;
    // Save the new order of the visible icons. They only use positions of icons from the same list, so that icons of
    // apps that aren't running keep their position.
    const auto keys = [this](const QList<int> &ids) {
        QStringList keys;
        for (const TrayIcon &icon : shown(ids))
            keys.append(icon.key());
        keys.removeDuplicates();
        return keys;
    };
    const QStringList pinned = keys(m_pinned), unpinned = keys(m_unpinned);
    for (const bool pinnedOnes : {true, false}) {
        QStringList present = pinnedOnes ? pinned : unpinned;
        const QStringList &others = pinnedOnes ? unpinned : pinned;
        QStringList order;
        for (const auto &[key, state] : m_saved.asKeyValueRange()) {
            if (state.pinned == pinnedOnes && !others.contains(key))
                order.append(key);
        }
        std::ranges::stable_sort(order, {}, [this](const QString &key) { return m_saved[key].index; });
        const QStringList shownKeys = present;
        for (QString &key : order) {
            if (shownKeys.contains(key))
                key = present.takeFirst();
        }
        order.append(present);
        for (int index = 0; index < order.size(); ++index)
            m_saved.insert(order[index], {pinnedOnes, index});
    }
    // Another bar on this screen may have saved changes in the meantime
    QJsonObject saved = readJson(m_file);
    for (const auto &[key, state] : m_saved.asKeyValueRange())
        saved.insert(key, QJsonObject{{u"is_pinned"_s, state.pinned}, {u"index"_s, state.index}});
    writeJson(m_file, saved);
}
