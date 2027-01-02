#pragma once

#include "addons/installer.h"

#include <QObject>
#include <QTimer>

struct AddonUpdate
{
    QString id;
    QString title;
    int version = 0;
};

// Checks for addon updates every hour and notifies the user once about each update
class AddonUpdates : public QObject
{
    Q_OBJECT

public:
    using MakeInstaller = std::function<std::shared_ptr<addons::Installer>()>;
    using Tell = std::function<void(const QString &title, const QString &message)>;

    explicit AddonUpdates(QObject *parent = nullptr);
    // For tests, which use a fake server and no real notifications
    AddonUpdates(MakeInstaller makeInstaller, Tell tell, QObject *parent = nullptr);

    // Does nothing if the user turned this off or the last check was less than an hour ago. The time of the last check
    // is saved, so restarting YASB doesn't start another one.
    void check();
    bool isChecking() const { return m_checking; }

    // Blocks while it waits for the server. Throws background::Failure if the repository can't be read.
    static QList<AddonUpdate> find(addons::Installer &installer);
    static std::pair<QString, QString> textFor(const QList<AddonUpdate> &updates);

private:
    void found(const QList<AddonUpdate> &updates);

    MakeInstaller m_makeInstaller;
    Tell m_tell;
    QTimer m_timer;
    bool m_checking = false;
};
