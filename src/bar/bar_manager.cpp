#include "bar/bar_manager.h"

#include "app/alerts.h"
#include "app/lifecycle.h"
#include "bar/bar_window.h"
#include "config/widget_files.h"
#include "core/paths.h"
#include "win/window/desktop.h"

#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QScreen>

namespace {

constexpr int RELOAD_DELAY = 200;
// Wait until the screens are stable after waking up
constexpr int MONITOR_CHECK_DELAY = 500;
// Wait until the bars and widgets have finished loading, so that only unused memory is paged out
constexpr int PAGE_OUT_DELAY = 5000;

// Whether the windows of the bars can be kept when the config changes. In that case only their content is rebuilt.
bool canKeepWindows(YasbConfig before, YasbConfig after)
{
    for (YasbConfig *config : {&before, &after}) {
        for (auto &[name, bar] : config->bars) {
            const BarConfig defaults;
            bar.edge = defaults.edge;
            bar.align = defaults.align;
            bar.length = defaults.length;
            bar.thickness = defaults.thickness;
            bar.margin = defaults.margin;
            bar.animation = defaults.animation;
            bar.widgets = defaults.widgets;
        }
    }
    return before == after;
}

QScreen *findScreen(const QString &name)
{
    if (name == u"primary"_s)
        return QGuiApplication::primaryScreen();
    for (QScreen *screen : QGuiApplication::screens()) {
        if (screen->name() == name)
            return screen;
    }
    qWarning().noquote() << u"Screen '%1' from config not found among connected screens."_s.arg(name);
    return nullptr;
}

} // namespace

BarManager::BarManager(const YasbConfig &config, QQmlEngine *engine)
    : m_config(config)
    , m_engine(engine)
    , m_monitors(win::displayMonitors())
{
    m_reloadFiles.setInterval(RELOAD_DELAY);
    m_pageOut.setInterval(PAGE_OUT_DELAY);
    m_checkMonitors.setInterval(MONITOR_CHECK_DELAY);
    for (QTimer *timer : {&m_reloadFiles, &m_pageOut, &m_checkMonitors})
        timer->setSingleShot(true);
    connect(&m_reloadFiles, &QTimer::timeout, this, &BarManager::reloadFiles);
    connect(&m_checkMonitors, &QTimer::timeout, this, &BarManager::checkMonitors);
    connect(&m_pageOut, &QTimer::timeout, this, [] {
        if (!SetProcessWorkingSetSizeEx(GetCurrentProcess(), SIZE_T(-1), SIZE_T(-1), 0))
            qWarning().noquote() << "Failed to page out idle memory:" << win::errorText();
    });

    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this] { screensChanged(u"a screen was added"_s); });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this] { screensChanged(u"a screen was removed"_s); });
    connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, [this] {
        const bool matters = std::ranges::any_of(m_config.bars, [](const auto &bar) {
            return bar.second.enabled && bar.second.screens.contains(u"primary"_s);
        });
        if (matters)
            screensChanged(u"the primary screen changed"_s);
    });
    // Qt has one QScreen per display device. If Windows assigns the devices to other monitors, the QScreen objects only
    // change their geometry and still have the name of the old monitor.
    for (const QScreen *screen : QGuiApplication::screens())
        connect(screen, &QScreen::geometryChanged, &m_checkMonitors, qOverload<>(&QTimer::start));
}

BarManager::~BarManager()
{
    closeBars();
}

void BarManager::closeBars()
{
    m_hotkeys.clear();
    std::exchange(m_bars, {}).clear();
    // The QML items of the bars must be deleted before their engine
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

QList<BarWindow *> BarManager::bars() const
{
    QList<BarWindow *> bars;
    for (const auto &bar : m_bars)
        bars.append(bar.get());
    return bars;
}

void BarManager::createBars()
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    const QStringList everyOther = {u"*"_s}, every = {u"**"_s};
    QHash<QString, QList<QScreen *>> named;
    QSet<QScreen *> taken;
    for (const auto &[name, bar] : std::as_const(m_config.bars)) {
        if (!bar.enabled || bar.screens == everyOther || bar.screens == every)
            continue;
        for (const QString &screenName : bar.screens) {
            if (QScreen *screen = findScreen(screenName)) {
                named[name].append(screen);
                taken.insert(screen);
            }
        }
    }
    for (const auto &[name, bar] : std::as_const(m_config.bars)) {
        if (!bar.enabled)
            continue;
        QList<QScreen *> targets = named.value(name);
        if (bar.screens == every) {
            targets = screens;
        } else if (bar.screens == everyOther) {
            targets = screens;
            targets.removeIf([&](QScreen *screen) { return taken.contains(screen); });
        }
        for (QScreen *screen : std::as_const(targets))
            m_bars.push_back(std::make_unique<BarWindow>(m_engine, name, screen, bar, m_revisions));
    }
    finishLoading();
}

void BarManager::finishLoading()
{
    reportUnusableWidgets();
    reportWidgetErrors();
    reportMissingSlots();
    m_hotkeys.set(bars());
    m_pageOut.start();
}

void BarManager::reloadConfig()
{
    try {
        applyConfig(config::read());
    } catch (const ConfigError &error) {
        qCritical().noquote() << error.message + u'\n' + error.details;
        showAlert(u"Failed to load recently updated config file."_s, error.message + u" It has not been loaded."_s,
                  error.details);
    }
}

void BarManager::applyConfig(const YasbConfig &config)
{
    if (config == m_config)
        return;
    qInfo() << "Configuration updated, reloading the bars.";
    const bool keep = canKeepWindows(m_config, config);
    m_config = config;
    if (keep) {
        for (const auto &bar : m_bars) {
            const BarConfig *wanted = m_config.bar(bar->name());
            if (*wanted != bar->config())
                bar->applyConfig(*wanted);
        }
        finishLoading();
    } else {
        closeBars();
        // Qt caches the file list of each folder and doesn't find layouts or themes that were added later
        m_engine->clearComponentCache();
        createBars();
    }
    emit configApplied();
}

void BarManager::screensChanged(const QString &reason)
{
    // One change can trigger several signals
    if (std::exchange(m_restarting, true))
        return;
    m_checkMonitors.stop();
    lifecycle::restart(u"Reloading Application because %1."_s.arg(reason));
}

QStringList BarManager::movedMonitors(const QMap<QString, QString> &before, const QMap<QString, QString> &after)
{
    QStringList moved;
    for (auto it = before.cbegin(); it != before.cend(); ++it) {
        if (after.key(it.value(), it.key()) != it.key())
            moved.append(it.value());
    }
    return moved;
}

void BarManager::checkMonitors()
{
    if (!movedMonitors(m_monitors, win::displayMonitors()).isEmpty())
        screensChanged(u"monitors changed display devices"_s);
}

QStringList BarManager::namedFiles() const
{
    QStringList files;
    for (const auto &bar : m_bars) {
        if (bar->file() != BarContent::builtinLayout())
            files.append(bar->file());
        if (const QString theme = BarContent::themeFile(bar->config()); !theme.isEmpty())
            files.append(theme);
    }
    files.removeDuplicates();
    return files;
}

bool BarManager::usesFile(const QString &path) const
{
    if (paths::isInside(path, paths::widgetsDir()))
        return true;
    const QString key = paths::key(path);
    const QStringList named = namedFiles();
    return std::ranges::any_of(named, [&](const QString &file) { return paths::key(file) == key; });
}

void BarManager::fileChanged(const QString &path)
{
    if (!usesFile(path))
        return;
    m_changedFiles.insert(path);
    m_reloadFiles.start();
}

QStringList BarManager::compileErrors(const QUrl &url) const
{
    const QQmlComponent component(m_engine, url);
    QStringList errors;
    for (const QQmlError &error : component.errors())
        errors.append(error.toString());
    return errors;
}

void BarManager::reloadFiles()
{
    QSet<QString> changed;
    QStringList failed;
    for (const QString &path : std::exchange(m_changedFiles, {})) {
        if (!QFileInfo(path).isFile()) {
            m_revisions.bump(path);
        } else if (const QStringList errors = compileErrors(m_revisions.nextUrl(path)); !errors.isEmpty()) {
            qCritical().noquote() << path << "has errors, bars keep the current version:" << errors.join(u"; "_s);
            failed += errors;
            continue;
        } else {
            m_revisions.accept(path);
        }
        changed.insert(paths::key(path));
    }
    bool rebuilt = false;
    for (const auto &bar : m_bars) {
        if (bar->uses(changed) || bar->widgetFilesChanged())
            rebuilt = bar->reload(changed) || rebuilt;
    }
    // The hotkeys belong to the widgets, which only change if the bar was rebuilt
    if (rebuilt) {
        m_hotkeys.set(bars());
        m_pageOut.start();
    }
    if (!failed.isEmpty())
        showAlert(u"A QML file has errors"_s,
                  u"The bars keep the version they show now. Fix the file and save it again."_s, failed.join(u'\n'));
}

void BarManager::reportWidgetErrors() const
{
    QMap<QString, QString> files;
    for (const auto &bar : m_bars) {
        for (const QList<WidgetFile> &slotFiles : widgets::ofBar(bar->config())) {
            for (const WidgetFile &file : slotFiles)
                files.insert(paths::key(file.path), file.path);
        }
    }
    QStringList errors;
    for (const QString &path : std::as_const(files))
        errors += compileErrors(m_revisions.url(path));
    if (errors.isEmpty())
        return;
    qCritical().noquote() << "Some widgets have errors and were left out of the bars:\n" + errors.join(u'\n');
    showAlert(u"Some widgets could not load"_s,
              u"Their QML files have errors, so the bars show them without these widgets."_s, errors.join(u'\n'));
}

void BarManager::reportUnusableWidgets() const
{
    if (const QString details = widgets::undefined(m_config).join(u'\n'); !details.isEmpty()) {
        qCritical().noquote() << "Undefined widget(s) in config.yaml:\n" + details;
        showAlert(u"Undefined widget(s) in config.yaml"_s,
                  u"Some widgets in your bars could not be found and were skipped."_s, details);
    }
    if (const QString details = widgets::outdated(m_config).join(u'\n'); !details.isEmpty()) {
        qCritical().noquote() << "Widget(s) that no longer fit this YASB:\n" + details;
        showAlert(u"Some of your widgets no longer fit this YASB"_s,
                  u"YASB uses its own widget of that name where it has one, and skips the rest."_s, details);
    }
}

void BarManager::reportMissingSlots() const
{
    QStringList missing;
    for (const auto &bar : m_bars) {
        // If the layout failed to load, there is already an alert for it
        if (!bar->showsItsFile())
            continue;
        QStringList available = bar->content()->slotNames();
        available.sort();
        for (const auto &[slot, names] : bar->config().widgets) {
            if (!names.isEmpty() && !available.contains(slot))
                missing.append(u" - \"%1\" in bar \"%2\": its layout has %3"_s.arg(
                    slot, bar->name(), available.isEmpty() ? u"no slots"_s : available.join(u", "_s)));
        }
    }
    missing.removeDuplicates();
    if (!missing.isEmpty())
        showAlert(u"Some widgets aren't shown"_s, u"They are in slots that the bar's layout doesn't have."_s,
                  missing.join(u'\n'));
}

void BarManager::runAction(BarAction action, const QString &screen)
{
    for (const auto &bar : m_bars) {
        if (screen.isEmpty() || bar->targetScreen()->name() == screen)
            bar->runAction(action);
    }
}
