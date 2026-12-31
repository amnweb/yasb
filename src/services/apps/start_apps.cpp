#include "services/apps/start_apps.h"

#include "core/background.h"
#include "win/events/folder_watch.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QTimer>

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>

namespace {

using namespace std::chrono_literals;
using winrt::Windows::ApplicationModel::Package;
using winrt::Windows::ApplicationModel::PackageCatalog;

// Installers change many files, so wait until there were no changes for this time
constexpr auto SETTLE_TIME = 5s;

// Frameworks don't contain apps
bool isFramework(const Package &package)
{
    try {
        return package.IsFramework();
    } catch (const winrt::hresult_error &) {
        // The package has already been removed
        return false;
    }
}

StartApps *current = nullptr;

class WindowsStart : public StartApps
{
public:
    explicit WindowsStart(QObject *parent)
        : StartApps(parent)
    {
        m_settle.setSingleShot(true);
        m_settle.setInterval(SETTLE_TIME);
        connect(&m_settle, &QTimer::timeout, this, [this] {
            qInfo() << "Apps were installed, removed or updated";
            read();
        });
        watchShortcuts();
        watchPackages();
        read();
    }

private:
    // Watches the folders where installers create the shortcuts of desktop apps
    void watchShortcuts()
    {
        for (const char *variable : {"APPDATA", "PROGRAMDATA"}) {
            const QString folder = qEnvironmentVariable(variable) + u"/Microsoft/Windows/Start Menu/Programs"_s;
            if (!QFileInfo(folder).isDir())
                continue;
            if (auto watch = win::FolderWatch::create(folder, true, [this](const QString &) { m_settle.start(); }))
                m_watches.push_back(std::move(watch));
        }
    }

    void watchPackages()
    {
        // Called on a thread of Windows
        const auto changed = [owner = QPointer(this)](bool isComplete, const Package &package) {
            if (!isComplete || isFramework(package))
                return;
            background::post([owner] {
                if (owner)
                    owner->m_settle.start();
            });
        };
        try {
            m_packages = PackageCatalog::OpenForCurrentUser();
            m_packages.PackageInstalling(
                [changed](const auto &, const auto &change) { changed(change.IsComplete(), change.Package()); });
            m_packages.PackageUninstalling(
                [changed](const auto &, const auto &change) { changed(change.IsComplete(), change.Package()); });
            m_packages.PackageUpdating(
                [changed](const auto &, const auto &change) { changed(change.IsComplete(), change.TargetPackage()); });
        } catch (...) {
            background::caught(u"Could not watch for changed packaged apps"_s);
        }
    }

    void read()
    {
        if (m_reading) {
            m_readAgain = true;
            return;
        }
        m_reading = true;
        background::run(
            this, readStart,
            [this](const StartContent &content, const QString &) {
                m_reading = false;
                setContent(content);
                if (std::exchange(m_readAgain, false))
                    read();
            },
            u"Could not read the apps in Start"_s, COINIT_APARTMENTTHREADED);
    }

    QTimer m_settle;
    std::vector<std::unique_ptr<win::FolderWatch>> m_watches;
    PackageCatalog m_packages{nullptr};
    bool m_reading = false;
    bool m_readAgain = false;
};

} // namespace

StartApps &StartApps::instance()
{
    if (current == nullptr)
        current = new WindowsStart(QCoreApplication::instance());
    return *current;
}

void StartApps::setInstance(StartApps *apps)
{
    current = apps;
}

void StartApps::setContent(const StartContent &content)
{
    if (m_loaded && content == m_content)
        return;
    m_content = content;
    m_loaded = true;
    emit changed();
}
