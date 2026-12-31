#include "app/application.h"

#include "app/addon_updates.h"
#include "app/alerts.h"
#include "app/app_window.h"
#include "app/command_server.h"
#include "app/config_watcher.h"
#include "app/lifecycle.h"
#include "app/setup.h"
#include "app/tray.h"
#include "bar/bar_manager.h"
#include "bar/graphics_memory.h"
#include "config/config.h"
#include "core/paths.h"
#include "icons/icon_service.h"
#include "qml_types/register_types.h"
#include "services/common/http.h"
#include "services/theme/windows_theme.h"
#include "updater/update_check.h"
#include "win/shell/shell.h"
#include "win/system/fonts.h"
#include "win/window/composition.h"

#include <QDesktopServices>
#include <QDir>

Application::Application(int &argc, char **argv)
    : QGuiApplication(argc, argv)
    , m_engine(std::make_unique<QQmlEngine>())
    , m_commands(std::make_unique<CommandServer>())
    , m_graphicsMemory(std::make_unique<GraphicsMemory>(nullptr))
{
    // Alerts and popups are windows too, and closing the last one must not exit YASB
    setQuitOnLastWindowClosed(false);
    http::useWindowsTls();
    registerQmlTypes();
    m_engine->addImportPath(paths::qmlDir());
    addImageProviders(m_engine.get());
    connect(new WindowsTheme(this), &WindowsTheme::darkChanged, &IconService::instance(), &IconService::reload);
    win::followInstalledFonts(this);
    // By default, Qt.openUrlExternally() blocks the GUI thread until Windows has opened the link
    for (const QString &scheme : {u"http"_s, u"https"_s, u"mailto"_s, u"file"_s, u"ms-settings"_s})
        QDesktopServices::setUrlHandler(scheme, this, "openUrl");
}

Application::~Application() = default;

int Application::run()
{
    const int code = start() ? exec() : 1;
    m_commands.reset();
    m_watcher.reset();
    m_tray.reset();
    m_updateCheck.reset();
    m_addonUpdates.reset();
    m_graphicsMemory.reset();
    appwindow::closeAll();
    m_bars.reset();
    closeAlerts();
    m_engine.reset();
    win::shutdownComposition();
    return code;
}

bool Application::event(QEvent *event)
{
    if (event->type() == QEvent::Quit) {
        // Windows or an installer asks YASB to close. By default, Qt cancels this if a window doesn't close immediately,
        // and popups don't because of their animation.
        lifecycle::exit(u"Exiting Application because Windows asked for it..."_s);
        return true;
    }
    return QGuiApplication::event(event);
}

void Application::openUrl(const QUrl &url)
{
    win::shellOpen(url.isLocalFile() ? QDir::toNativeSeparators(url.toLocalFile()) : url.toString(QUrl::FullyEncoded));
}

bool Application::start()
{
    try {
        startBars(config::load());
    } catch (const ConfigError &error) {
        if (showSetup())
            return true;
        showFatalAlert(u"YASB could not start"_s, error.message, error.details);
        return false;
    }
    return true;
}

void Application::startBars(const YasbConfig &config)
{
    m_bars = std::make_unique<BarManager>(config, m_engine.get());
    m_bars->createBars();
    m_commands->setBars(m_bars.get());
    m_watcher = std::make_unique<ConfigWatcher>(m_bars.get(), nullptr);
    m_updateCheck = std::make_unique<UpdateCheck>();
    m_tray = std::make_unique<Tray>(m_engine.get(), m_updateCheck.get());
    if (config.updateCheck)
        m_updateCheck->start();
    m_addonUpdates = std::make_unique<AddonUpdates>();
}

bool Application::showSetup()
{
    const auto reason = setupfiles::reason();
    if (!reason)
        return false;
    auto setup = std::make_unique<Setup>(*reason);
    // Queued, so that the setup window is closed before the bars start
    connect(setup.get(), &Setup::finished, this, &Application::finishSetup, Qt::QueuedConnection);
    if (!setup->show(m_engine.get()))
        return false;
    // From here on the window owns it
    setup.release();
    return true;
}

void Application::finishSetup()
{
    try {
        startBars(config::load());
    } catch (const ConfigError &error) {
        showFatalAlert(u"YASB could not start"_s, error.message, error.details);
        QCoreApplication::exit(1);
    }
}
