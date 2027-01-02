#pragma once

#include <QList>
#include <QString>

// A host from ~/.ssh/config
struct SshHost
{
    QString host;
    QString address;
    QString user;
    QString port;
    QString identityFile;

    bool operator==(const SshHost &) const = default;
};

// Entries with patterns such as Host * are left out
QList<SshHost> parseSshConfig(const QString &text);
// Returns the text with a new host at the end
QString addSshHost(const QString &text, const SshHost &host);
// Returns the text with a changed host. Other settings in its block are kept, for example ProxyJump.
QString replaceSshHost(const QString &text, const QString &name, const SshHost &host);
