#pragma once

#include <QString>

namespace updater {

// The running version of YASB
struct Build
{
    // For example 3.0.0
    QString version;
    // stable, preview, dev or pr
    QString channel;
    // Only set for preview and dev builds
    QString commit;

    static Build current();
    // Parses the values from the build: stable, preview-<commit>, dev-<commit> or pr-<number>
    static Build from(const QString &version, const QString &channel);
};

// A YASB release on GitHub with the installer for this PC
struct Release
{
    QString channel;
    // For example 3.1.0. For a preview or dev release, this is the commit.
    QString version;
    // In Markdown
    QString changelog;
    QString installerUrl;
    // In bytes, or 0 if it is unknown
    qint64 size = 0;
    // The SHA-256 hash of the installer as hex. Empty if it is unknown.
    QByteArray checksum;

    QString installerName() const;
    // For example "Version 3.1.0" or "New Dev Build (f9332be4)"
    QString title() const;
    bool isNewerThan(const Build &build) const;
};

// Preview and dev have a single release that is replaced by every build. The builds are identified by their commit.
bool isRolling(const QString &channel);

} // namespace updater
