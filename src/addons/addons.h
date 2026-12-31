#pragma once

#include "addons/addon_settings.h"
#include "addons/installer.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

// What the Addons window shows and does. Everything that waits for the server or the disk runs in the background.
class Addons : public QObject
{
    Q_OBJECT
    // loading, ready or failed
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    // Sorted from newest to oldest
    Q_PROPERTY(QVariantList addons READ addons NOTIFY listsChanged)
    Q_PROPERTY(QVariantList installed READ installed NOTIFY listsChanged)
    // Installs per addon in the last 7 and 30 days, as {id: {week, month}}
    Q_PROPERTY(QVariantMap popular READ popular NOTIFY popularChanged)
    // The ids of the addons being installed or updated
    Q_PROPERTY(QVariantList busy READ busy NOTIFY busyChanged)
    // Installing a config replaces the whole config folder, so it can't run at the same time as other installs
    Q_PROPERTY(bool configBusy READ configBusy NOTIFY busyChanged)
    Q_PROPERTY(QString repository READ repository CONSTANT)
    Q_PROPERTY(QString configFile READ configFile CONSTANT)
    Q_PROPERTY(QString docsUrl READ docsUrl CONSTANT)
    Q_PROPERTY(QString privacyUrl READ privacyUrl CONSTANT)
    Q_PROPERTY(bool countInstalls READ countInstalls NOTIFY settingsChanged)
    Q_PROPERTY(bool checkUpdates READ checkUpdates NOTIFY settingsChanged)
    // Whether to show the notice that installs are counted
    Q_PROPERTY(bool showNotice READ showNotice NOTIFY settingsChanged)

public:
    explicit Addons(QObject *parent = nullptr);
    explicit Addons(std::shared_ptr<addons::Installer> installer, QObject *parent = nullptr);

    // Waits for running installs, so that none of them is interrupted
    void wait() { m_writes.wait(); }
    // Set when the window closes to be opened again. Contains the addon to show then.
    std::optional<QString> reopening() const { return m_reopening; }

    QString state() const { return m_state; }
    QString error() const { return m_error; }
    QVariantList addons() const { return m_addons; }
    QVariantList installed() const { return m_installed; }
    QVariantMap popular() const { return m_popular; }
    QVariantList busy() const { return m_busy; }
    bool configBusy() const { return m_configBusy; }
    QString repository() const;
    QString configFile() const;
    QString docsUrl() const;
    QString privacyUrl() const;
    bool countInstalls() const { return m_settings.countInstalls; }
    bool checkUpdates() const { return m_settings.checkUpdates; }
    bool showNotice() const { return m_settings.countInstalls && !m_settings.noticeSeen; }

    Q_INVOKABLE void closeNotice();
    Q_INVOKABLE void setCountInstalls(bool on);
    Q_INVOKABLE void setCheckUpdates(bool on);
    // Closes the window and opens it again with this addon
    Q_INVOKABLE void reopen(const QString &id);
    Q_INVOKABLE void refresh();
    // Installs the newest version
    Q_INVOKABLE void install(const QString &id);
    // Reads the manifest of a GitHub link and emits linkChecked. If this is called again before that, only the last
    // link is reported.
    Q_INVOKABLE void checkLink(const QString &link);
    Q_INVOKABLE void installLink(const QVariantMap &checked);
    Q_INVOKABLE void update(const QString &id);
    // Whether the user changed files of the addon. An update would overwrite them.
    Q_INVOKABLE bool changed(const QString &id);
    // Updates everything except configs and addons with changed files. Returns the IDs of the changed ones.
    Q_INVOKABLE QStringList updateAll();
    Q_INVOKABLE void loadReadme(const QString &id);
    Q_INVOKABLE void loadAuthor(const QString &author);
    Q_INVOKABLE void openFolder(const QString &folder);
    Q_INVOKABLE void open(const QString &url);
    Q_INVOKABLE void copy(const QString &text);

Q_SIGNALS:
    void stateChanged();
    void listsChanged();
    void busyChanged();
    void settingsChanged();
    void popularChanged();
    void messageRequested(const QString &title, const QString &message);
    // The README and the changelog of the version. Both are empty if they can't be read.
    void readmeLoaded(const QString &id, const QString &readme, const QString &changes);
    // The result of authorStatistics() with a status: loading, ready or missing
    void statisticsLoaded(const QString &author, const QVariantMap &statistics);
    // The avatar is empty if the author has none
    void avatarLoaded(const QString &author, const QString &url);
    // The manifest with its link and whether the addon is already installed, or just an error
    void linkChecked(const QVariantMap &checked);

private:
    void saveSettings(const addons::Settings &settings);
    void setState(const QString &state, const QString &error = {});
    void setInstalled(const QVariantList &installed);
    void showStatistics(const QString &author, const QString &status);
    // Runs work in the background unless another install blocks it. work returns a message for the user.
    void workOn(const QString &id, const QString &type, const QString &failure, std::function<QString()> work);

    std::shared_ptr<addons::Installer> m_installer;
    background::Tasks m_writes;
    QString m_state = u"loading"_s;
    QString m_error;
    QVariantList m_addons;
    QVariantList m_installed;
    QVariantMap m_popular;
    QVariantList m_busy;
    bool m_configBusy = false;
    addons::Settings m_settings = addons::Settings::load();
    int m_linkChecks = 0;
    std::optional<QString> m_reopening;
};
