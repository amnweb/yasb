#pragma once

#include "addons/config_swap.h"
#include "addons/repository.h"

namespace addons {

struct Installed
{
    QString id;
    // widget, theme, layout or config
    QString type;
    QString folder;
};

struct Newer
{
    // The version an update would install, or 0 if there is none
    int version = 0;
    // Why there is no update, for example because the addon is up to date
    QString why = {};
};

// Installs and updates widgets, themes, layouts and configs. They can come from the addons repository, from a GitHub
// link or from YASB's built-in widgets. All functions block while they wait for the server and throw
// background::Failure on errors. They can be called from any thread. The destructor waits until the installs have been
// counted.
class Installer
{
public:
    explicit Installer(Web web = Web::internet(), BarProcess bar = BarProcess::yasb());

    Repository &repository() { return m_repository; }

    // Install an addon from the repository, or from a GitHub repository with the given manifest. For a config, they
    // return the path of the ZIP file with the user's old config.
    QString installRelease(const QJsonObject &entry, const QJsonObject &release);
    QString installLink(const QString &link, const QJsonObject &manifest);
    // Copies a built-in widget: either all of it, or just a file that changes its settings. Returns the new folder.
    QString copyBuiltin(const QString &widget, const std::optional<QString> &settings);

    // Reads the manifest of a GitHub repository. Throws if YASB can't install it.
    QJsonObject linkManifest(const QString &link) const;
    // Throws if the addons repository already has an addon with this ID. IDs must be unique, because the folder is
    // named after the ID and config.yaml refers to it.
    void checkNotOfficial(const QJsonObject &manifest);

    Newer newer(const QString &folder, const QJsonObject &manifest);
    // Installs the update found by newer. Returns a message, for example "updated to v2".
    QString update(const QString &folder, const QJsonObject &manifest);
    // Whether there is an open issue for the installed version
    bool hasKnownProblems(const QJsonObject &manifest);

private:
    void count(const QString &id, int version, bool isUpdate);

    Repository m_repository;
    BarProcess m_bar;
    background::Tasks m_counting;
};

// Removes .git and trailing slashes, so the result looks like https://github.com/amnweb/clock
QString cleanLink(const QString &link);

// The target folder of an addon. Configs go to the config folder, everything else has its own folder.
QString folderFor(const QString &id, const QString &type);
// Everything that was installed from the addons repository, from GitHub or from YASB. Doesn't include the user's own
// widgets.
QList<Installed> installed();

// Reads the manifest in a folder. Returns nothing if it is missing or invalid.
std::optional<QJsonObject> manifestIn(const QString &folder);
// The title from the manifest, or the name of the folder
QString titleOf(const QString &folder, const std::optional<QJsonObject> &manifest);
// Where an addon comes from: yasb-addons, YASB, a GitHub repository or custom
QString sourceOf(const std::optional<QJsonObject> &manifest);

// Saves a hash of every file, to find out later whether the user changed the addon
void writeFilesList(const QString &folder);
bool isChanged(const QString &folder);

} // namespace addons
