#pragma once

#include "services/updates/update_tools.h"

#include <QMap>
#include <QObject>

// The versions skipped by the user, shared by all widgets. Newer versions are shown again.
class SkippedVersions : public QObject
{
    Q_OBJECT

public:
    struct Version
    {
        QString name;
        QString version;
    };

    static SkippedVersions &instance();

    bool contains(const QString &source, const updates::Update &update) const;
    void add(const QString &source, const updates::Update &update);
    void remove(const QString &source, const QString &id);
    // The key contains the source and the ID
    const QMap<std::pair<QString, QString>, Version> &all() const { return m_versions; }
    // Reads the file again. Only used in tests.
    void load();

Q_SIGNALS:
    void changed();

private:
    SkippedVersions();
    void save();

    QMap<std::pair<QString, QString>, Version> m_versions;
};
