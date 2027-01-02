#pragma once

#include <QHash>
#include <QString>
#include <QUrl>

// QML caches compiled files by URL and keeps files that are still in use. To load a new version, the URL needs a
// different revision number. The bars use the accepted revision, and the check of a changed file uses the next one.
class Revisions
{
public:
    QUrl url(const QString &path) const;
    QUrl nextUrl(const QString &path);
    void accept(const QString &path);
    void bump(const QString &path);

private:
    QHash<QString, int> m_accepted;
    QHash<QString, int> m_latest;
};
