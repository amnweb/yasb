#include "app/setup.h"

#include "app/app_window.h"
#include "app/lifecycle.h"
#include "cloud/session.h"
#include "config/widget_files.h"
#include "core/links.h"
#include "core/paths.h"
#include "updater/update.h"
#include "win/shell/shell.h"
#include "win/window/composition.h"

#include <QDir>
#include <QFontDatabase>
#include <QWindow>

Setup::Setup(setupfiles::Reason reason, QObject *parent)
    : QObject(parent)
    , m_reason(reason)
    , m_iconFontMissing(!QFontDatabase::families().contains(u"Segoe Fluent Icons"_s))
{
}

bool Setup::show(QQmlEngine *engine)
{
    QWindow *const window = appwindow::show(engine, u"Yasb.Setup"_s, u"SetupWindow"_s,
                                            {{u"setup"_s, QVariant::fromValue(this)}});
    if (window == nullptr)
        return false;
    connect(window, &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible && !m_done)
            lifecycle::exit(u"Exiting Application, the setup was closed before it finished..."_s);
    });
    qInfo() << "Showing the setup for" << (upgrade() ? "a config from YASB 2" : "a new config");
    return true;
}

QString Setup::configFolder() const
{
    return QDir::toNativeSeparators(paths::configDir());
}

bool Setup::backdropSupported() const
{
    return win::hostBackdropSupported();
}

bool Setup::canCheckForUpdates() const
{
    return updater::canUpdate({});
}

QString Setup::iconUrl() const
{
    return QUrl::fromLocalFile(paths::appIcon()).toString();
}

QString Setup::docsUrl() const
{
    return links::docs();
}

QString Setup::cloudUrl() const
{
    return QString::fromLatin1(cloud::WEBSITE_URL);
}

QString Setup::themeName() const
{
    return QString::fromLatin1(setupfiles::THEME_NAME);
}

QVariantMap Setup::manifests() const
{
    return widgets::builtinManifests();
}

QString Setup::finish(const QVariantMap &choices)
{
    if (m_done)
        return {};
    const auto picked = setupfiles::Choices::fromQml(choices);
    if (!picked)
        return u"The choices could not be used. The log has the details."_s;
    if (const QString error = setupfiles::write(*picked); !error.isEmpty())
        return error;
    // If this is off, also remove an entry from a previous installation
    if (picked->autostart)
        win::autostart::enable(QCoreApplication::applicationFilePath());
    else
        win::autostart::disable();
    m_done = true;
    emit finished();
    return {};
}

void Setup::open(const QString &url)
{
    win::shellOpen(url);
}

void Setup::restart()
{
    m_done = true;
    lifecycle::restart(u"Restarting YASB to look for the icon font again..."_s);
}

void Setup::quit()
{
    m_done = true;
    lifecycle::exit(u"Exiting Application from the setup..."_s);
}
