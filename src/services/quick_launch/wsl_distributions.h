#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// A Linux distribution that is installed in WSL
struct WslDistribution
{
    QString name;
    // The WSL version, 1 or 2
    QString version;
    bool isDefault = false;
    bool isRunning = false;
};

// Decodes the output of wsl.exe. It is UTF-16 unless WSL_UTF8 is set.
QString wslText(const QByteArray &output);
// Parses the output of wsl --list --verbose. The running distributions come from wsl --list --running --quiet, because
// the state in the first list is translated.
QList<WslDistribution> parseInstalledWsl(const QString &list, const QString &running);
// Parses the output of wsl --list --online. Returns the names and descriptions of available distributions.
QList<std::pair<QString, QString>> parseOnlineWsl(const QString &list);
