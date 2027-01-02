#pragma once

#include "addons/addon.h"

#include <QDate>

namespace addons {

// The installs and updates of a day, or of a week that ends with this day
struct InstallCount
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(QString date READ dateText CONSTANT)
    Q_PROPERTY(int installs MEMBER installs CONSTANT)
    Q_PROPERTY(int updates MEMBER updates CONSTANT)

public:
    // Such as 2026-11-22
    QString dateText() const { return date.toString(Qt::ISODate); }

    QDate date;
    int installs = 0;
    int updates = 0;
};

struct AuthorAddon : public Addon
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(int installs MEMBER installs CONSTANT)
    Q_PROPERTY(int updates MEMBER updates CONSTANT)
    Q_PROPERTY(int place MEMBER place CONSTANT)
    Q_PROPERTY(QList<addons::InstallCount> trend MEMBER trend CONSTANT)
    Q_PROPERTY(bool falling MEMBER isFalling CONSTANT)

public:
    int installs = 0;
    int updates = 0;
    // The rank among all addons installed this month, or 0 if it wasn't installed
    int place = 0;
    // The last 14 days without today, and whether the second week had less than the first one
    QList<InstallCount> trend;
    bool isFalling = false;
};

// The numbers on an author's page. They are for all addons of the author together.
struct AuthorStatistics
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(int installs MEMBER installs CONSTANT)
    Q_PROPERTY(int updates MEMBER updates CONSTANT)
    Q_PROPERTY(int week MEMBER week CONSTANT)
    Q_PROPERTY(int month MEMBER month CONSTANT)
    Q_PROPERTY(QList<addons::AuthorAddon> addons MEMBER addons CONSTANT)
    Q_PROPERTY(QList<addons::InstallCount> days MEMBER days CONSTANT)
    Q_PROPERTY(QList<addons::InstallCount> weeks MEMBER weeks CONSTANT)

public:
    int installs = 0;
    int updates = 0;
    // The installs of the last 7 and 30 days
    int week = 0;
    int month = 0;
    QList<AuthorAddon> addons;
    // The last 30 days and the last 13 weeks
    QList<InstallCount> days;
    QList<InstallCount> weeks;
};

// all contains the addons of every author, and counts is the result of Repository::statistics()
AuthorStatistics authorStatistics(const QString &author, const QList<Addon> &all, const QJsonObject &counts);

} // namespace addons
