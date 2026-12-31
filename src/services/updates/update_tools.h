#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <chrono>
#include <functional>

// The sources of updates for this PC
namespace updates {

struct Update
{
    QString id;
    QString name;
    // In the format of the tool. Empty for Windows updates.
    QString installedVersion;
    QString availableVersion;
    // Additional values of this source for QML
    QVariantMap details = {};

    bool operator==(const Update &) const = default;
};

struct Found
{
    // Whether the tool is installed
    bool installed = true;
    QList<Update> updates;
    bool restartRequired = false;
};

struct Tool
{
    // windows, winget or scoop
    QString id;
    QString name;
    // The delay before the first check after the start. Windows is often still busy then, and the tools should not all
    // run at the same time.
    std::chrono::milliseconds firstCheck;
    // These functions block and throw background::Failure
    std::function<Found()> check;
    // Returns when the user has closed the terminal. Null for Windows, which installs its updates itself.
    std::function<void(const QStringList &ids)> install = {};
};

const QList<Tool> &tools();
// Replaces the tools in tests
void setTools(const QList<Tool> &tools);

} // namespace updates
