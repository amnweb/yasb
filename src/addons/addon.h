#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

namespace addons {

enum class Type { Widget, Theme, Layout, Config };

// The name of a type in manifests, index.json and the folders of yasb-addons, such as widget
QString nameOf(Type type);
std::optional<Type> typeNamed(const QString &name);

// An addon from the addons repository, with its newest version
struct Addon
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(QString type READ typeName CONSTANT)
    Q_PROPERTY(QString author MEMBER author CONSTANT)
    Q_PROPERTY(QString title MEMBER title CONSTANT)
    Q_PROPERTY(QString description MEMBER description CONSTANT)
    Q_PROPERTY(QString released MEMBER released CONSTANT)
    Q_PROPERTY(bool broken MEMBER isBroken CONSTANT)
    Q_PROPERTY(QString cover MEMBER cover CONSTANT)
    Q_PROPERTY(QStringList previews MEMBER previews CONSTANT)
    Q_PROPERTY(QString pageUrl MEMBER pageUrl CONSTANT)

public:
    QString typeName() const { return nameOf(type); }

    QString id;
    Type type = Type::Widget;
    QString author;
    QString title;
    QString description;
    int version = 0;
    int firstVersion = 0;
    // The date of the newest version, such as 2026-11-22
    QString released;
    // Whether the newest version has known problems
    bool isBroken = false;
    // The URLs of the images. The cover is empty if there is none.
    QString cover;
    QStringList previews;
    // The path in the repository, such as widgets/amnweb/clock, and its page on GitHub
    QString folder;
    QString pageUrl;
};

// An installed addon on the Installed page
struct InstalledAddon
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(QString type READ typeName CONSTANT)
    Q_PROPERTY(QString title MEMBER title CONSTANT)
    Q_PROPERTY(int version MEMBER version CONSTANT)
    Q_PROPERTY(QString source MEMBER source CONSTANT)
    Q_PROPERTY(bool external MEMBER isExternal CONSTANT)
    Q_PROPERTY(int update MEMBER update CONSTANT)
    Q_PROPERTY(QString note MEMBER note CONSTANT)
    Q_PROPERTY(QString problem MEMBER problem CONSTANT)
    Q_PROPERTY(QString folder MEMBER folder CONSTANT)

public:
    QString typeName() const { return nameOf(type); }

    QString id;
    Type type = Type::Widget;
    QString title;
    int version = 0;
    QString source;
    // Whether it was installed from a GitHub link
    bool isExternal = false;
    // The version an update would install, or 0 if there is none
    int update = 0;
    // Why there is no update. Empty if the addon is up to date.
    QString note;
    // A warning, or empty
    QString problem;
    QString folder;
};

// An addon behind a GitHub link that the user can install
struct LinkedAddon
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(QString type READ typeName CONSTANT)
    Q_PROPERTY(QString title MEMBER title CONSTANT)
    Q_PROPERTY(QString description MEMBER description CONSTANT)
    Q_PROPERTY(int version MEMBER version CONSTANT)
    Q_PROPERTY(QString link MEMBER link CONSTANT)
    Q_PROPERTY(bool exists MEMBER exists CONSTANT)

public:
    QString typeName() const { return nameOf(type); }

    QString id;
    Type type = Type::Widget;
    QString title;
    QString description;
    int version = 0;
    QString link;
    // Whether an addon with this ID is already installed
    bool exists = false;
    // The manifest the user agreed to. The downloaded files must contain the same one.
    QJsonObject manifest;
};

// How often an addon was installed in the last 7 and 30 days
struct Popularity
{
    Q_GADGET
    QML_ANONYMOUS
    Q_PROPERTY(int week MEMBER week CONSTANT)
    Q_PROPERTY(int month MEMBER month CONSTANT)

public:
    int week = 0;
    int month = 0;
};

} // namespace addons
