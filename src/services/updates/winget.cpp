#include "services/updates/winget.h"

#include "core/background.h"
#include "services/updates/update_terminal.h"
#include "win/text.h"

#include <QStandardPaths>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.Management.Deployment.h>

using background::Failure;
using namespace std::chrono_literals;
using namespace winrt::Microsoft::Management::Deployment;

namespace {

constexpr auto PATIENCE = 2min;

// The class IDs of winget for other programs, from
// https://github.com/microsoft/winget-cli/blob/master/src/Microsoft.Management.Deployment/Public/ComClsids.h
constexpr winrt::guid PACKAGE_MANAGER{0xC53A4F16, 0x787E, 0x42A4, {0xB3, 0x04, 0x29, 0xEF, 0xFB, 0x4B, 0xF5, 0x97}};
constexpr winrt::guid FIND_OPTIONS{0x572DED96, 0x9C60, 0x4526, {0x8F, 0x92, 0xEE, 0x7D, 0x91, 0xD3, 0x8C, 0x1A}};
constexpr winrt::guid CATALOG_OPTIONS{0x526534B8, 0x7E46, 0x47C8, {0x84, 0x16, 0xB1, 0x68, 0x5C, 0x32, 0x7D, 0x37}};

template<typename T>
T make(const winrt::guid &id)
{
    return winrt::create_instance<T>(id, CLSCTX_LOCAL_SERVER);
}

template<typename Operation>
auto finish(const Operation &operation)
{
    if (operation.wait_for(PATIENCE) == winrt::Windows::Foundation::AsyncStatus::Started) {
        operation.Cancel();
        throw Failure{u"Winget took longer than 2 minutes to answer."_s};
    }
    return operation.GetResults();
}

} // namespace

updates::Found winget::check()
{
    if (QStandardPaths::findExecutable(u"winget"_s).isEmpty())
        return {.installed = false};
    const auto manager = make<PackageManager>(PACKAGE_MANAGER);
    const auto options = make<CreateCompositePackageCatalogOptions>(CATALOG_OPTIONS);
    // Compares the installed apps with all catalogs except the ones that have to be selected explicitly
    options.CompositeSearchBehavior(CompositeSearchBehavior::LocalCatalogs);
    for (const PackageCatalogReference &catalog : manager.GetPackageCatalogs()) {
        if (catalog.Info().Explicit())
            continue;
        catalog.AcceptSourceAgreements(true);
        options.Catalogs().Append(catalog);
    }
    const ConnectResult connected = finish(manager.CreateCompositePackageCatalog(options).ConnectAsync());
    if (connected.Status() != ConnectResultStatus::Ok)
        throw Failure{u"Winget could not open its sources. Check the internet connection."_s};
    const FindPackagesResult result = finish(
        connected.PackageCatalog().FindPackagesAsync(make<FindPackagesOptions>(FIND_OPTIONS)));
    if (result.Status() != FindPackagesResultStatus::Ok) {
        qInfo() << "winget could not list the packages:" << int(result.Status());
        throw Failure{u"Winget could not list the updates."_s};
    }
    updates::Found found;
    for (const MatchResult &match : result.Matches()) {
        const CatalogPackage package = match.CatalogPackage();
        if (!package.IsUpdateAvailable())
            continue;
        const PackageVersionInfo installed = package.InstalledVersion(), available = package.DefaultInstallVersion();
        if (installed == nullptr || available == nullptr)
            continue;
        found.updates.append({.id = win::text(package.Id()),
                              .name = win::text(package.Name()),
                              .installedVersion = win::text(installed.Version()),
                              .availableVersion = win::text(available.Version()),
                              .details = {{u"origin"_s, win::text(available.PackageCatalog().Info().Name())}}});
    }
    std::ranges::sort(found.updates, [](const updates::Update &left, const updates::Update &right) {
        return left.name.compare(right.name, Qt::CaseInsensitive) < 0;
    });
    return found;
}

void winget::install(const QStringList &ids)
{
    QStringList commands;
    for (const QString &id : ids) {
        commands.append(u"Write-Host %1 -ForegroundColor Cyan"_s.arg(terminal::quoted(u">> Upgrading "_s + id)));
        commands.append(u"winget upgrade --id %1 --exact --accept-source-agreements --accept-package-agreements "
                        "--disable-interactivity"_s.arg(terminal::quoted(id)));
    }
    terminal::run(u"YASB: winget updates"_s, commands);
}
