#pragma once

#include "cloud/api.h"
#include "cloud/backup_list.h"
#include "cloud/cloud_settings.h"
#include "cloud/outside.h"
#include "cloud/sign_in.h"
#include "core/background.h"

#include <QElapsedTimer>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>
#include <optional>

// The backend of the Cloud window. Everything that waits for the server or the disk runs in the background.
class Cloud : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Cloud is created by YASB")
    Q_PROPERTY(QString iconUrl READ iconUrl CONSTANT)
    Q_PROPERTY(QString termsUrl READ termsUrl CONSTANT)
    Q_PROPERTY(QString privacyUrl READ privacyUrl CONSTANT)
    Q_PROPERTY(int noteMaxLength READ noteMaxLength CONSTANT)
    // loading, connect, backups or settings
    Q_PROPERTY(QString page READ page NOTIFY pageChanged)
    // idle, connecting or waiting. In the waiting state, the user has to approve the code in the browser.
    Q_PROPERTY(QString signInState READ signInState NOTIFY signInChanged)
    Q_PROPERTY(QString userCode READ userCode NOTIFY signInChanged)
    Q_PROPERTY(QString accountEmail READ accountEmail NOTIFY accountChanged)
    // normal, caution or critical
    Q_PROPERTY(QString accountState READ accountState NOTIFY accountChanged)
    Q_PROPERTY(QString accountPlan READ accountPlan NOTIFY accountChanged)
    Q_PROPERTY(QString accountProblem READ accountProblem NOTIFY accountChanged)
    Q_PROPERTY(QString usageText READ usageText NOTIFY accountChanged)
    // From 0 to 1, or -1 if there is no limit
    Q_PROPERTY(double storageUsed READ storageUsed NOTIFY accountChanged)
    Q_PROPERTY(bool canWrite READ canWrite NOTIFY accountChanged)
    // Whether a backup, restore or copy is running, and its current step
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString busyText READ busyText NOTIFY busyChanged)
    Q_PROPERTY(QObject *backups READ backups CONSTANT)
    // Empty until the first backups have been loaded
    Q_PROPERTY(QString emptyMessage READ emptyMessage NOTIFY listChanged)
    Q_PROPERTY(QVariantList excludeRules READ excludeRules NOTIFY settingsChanged)
    Q_PROPERTY(bool autoBackup READ autoBackup NOTIFY settingsChanged)
    Q_PROPERTY(bool debugLogging READ debugLogging NOTIFY settingsChanged)
    Q_PROPERTY(QString logFile READ logFile CONSTANT)
    Q_PROPERTY(QString alwaysKept READ alwaysKept CONSTANT)
    Q_PROPERTY(QString infoTitle READ infoTitle NOTIFY infoChanged)
    Q_PROPERTY(QString infoMessage READ infoMessage NOTIFY infoChanged)
    // informational or warning, or empty if there is no message
    Q_PROPERTY(QString infoSeverity READ infoSeverity NOTIFY infoChanged)

public:
    explicit Cloud(cloud::Outside outside = {}, QObject *parent = nullptr);

    // Waits for running tasks, for example a restore that is already replacing files
    void wait() { m_tasks.wait(); }

    QString iconUrl() const;
    QString termsUrl() const;
    QString privacyUrl() const;
    int noteMaxLength() const;
    QString page() const { return m_page; }
    QString signInState() const { return m_signInState; }
    QString userCode() const { return m_code.text; }
    QString accountEmail() const { return m_account ? m_account->email : QString(); }
    QString accountState() const { return m_account ? m_account->state() : u"normal"_s; }
    QString accountPlan() const { return m_account ? m_account->planText() : QString(); }
    QString accountProblem() const { return m_account ? m_account->problem() : QString(); }
    QString usageText() const { return m_account ? m_account->usageText() : QString(); }
    double storageUsed() const { return m_account ? m_account->storageUsed() : -1; }
    bool canWrite() const { return m_account && m_account->canWrite; }
    bool busy() const { return m_busy; }
    QString busyText() const { return m_busyText; }
    QObject *backups() const { return m_backups; }
    QString emptyMessage() const { return m_emptyMessage; }
    QVariantList excludeRules() const { return QVariant(m_settings.exclude).toList(); }
    bool autoBackup() const { return m_settings.autoBackup; }
    bool debugLogging() const { return m_settings.detailedLog; }
    QString logFile() const;
    QString alwaysKept() const;
    QString infoTitle() const { return m_info.title; }
    QString infoMessage() const { return m_info.message; }
    QString infoSeverity() const { return m_info.severity; }

    // Called when the window has been created
    Q_INVOKABLE void start();
    // Called when the window closes
    Q_INVOKABLE void shutdown();

    Q_INVOKABLE void signIn();
    Q_INVOKABLE void cancelSignIn();
    Q_INVOKABLE void reopenBrowser();
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void manageAccount();
    Q_INVOKABLE void openUrl(const QString &url);

    // Loads the next page when the user scrolls to the end of the list
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE void search(const QString &text);
    Q_INVOKABLE void backup(const QString &note);
    Q_INVOKABLE void restore(const QString &id);
    // Saves the copy in a new folder inside the given one
    Q_INVOKABLE void saveCopy(const QString &id, const QUrl &folder);
    Q_INVOKABLE void rename(const QString &id, const QString &note);
    Q_INVOKABLE void share(const QString &id);
    Q_INVOKABLE void unshare(const QString &id);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void copyText(const QString &text);

    Q_INVOKABLE void openSettings();
    Q_INVOKABLE void closeSettings();
    Q_INVOKABLE void setDebugLogging(bool on);
    Q_INVOKABLE void setAutoBackup(bool on);
    Q_INVOKABLE void addRule(const QString &rule);
    Q_INVOKABLE void removeRule(const QString &rule);
    // Shows a message with the files that are excluded by the rules
    Q_INVOKABLE void previewExcluded();
    Q_INVOKABLE void openDocs();
    Q_INVOKABLE void openLogFolder();

Q_SIGNALS:
    void pageChanged();
    void signInChanged();
    void accountChanged();
    void busyChanged();
    void listChanged();
    void settingsChanged();
    void infoChanged();
    void messageRequested(const QString &title, const QString &message);
    void shareLinkReady(const QString &url);

private:
    struct Info
    {
        QString title;
        QString message;
        QString severity;
    };
    using Failed = std::function<void(const cloud::ApiError &)>;

    // Runs work in the background, then calls done with the result or failed with the error. After a stop, neither is
    // called.
    template<typename Work, typename Done>
    void run(const std::stop_source &stop, Work work, Done done, Failed failed);
    // The same for a backup, restore or copy. Only one of them runs at a time, and work also gets a cloud::Status.
    template<typename Work, typename Done>
    void operate(Work work, Done done);
    // Returns a handler that shows the error with this title
    Failed show(const QString &title);
    void stopWork();

    void setPage(const QString &page);
    void setSignIn(const QString &state, const cloud::SignInCode &code = {});
    void setBusy(bool busy, const QString &text = {});
    void setInfo(const Info &info);
    void showConnect();
    // Runs action when the spinner has been visible for long enough
    void settle(std::function<void()> action);
    void loadAccount(bool withBackups);
    void loadBackups(int offset);
    void showList(const QList<cloud::Backup> &backups, int total, const QString &emptyMessage);
    // Returns false if the settings can't be saved. They are still used until the window closes.
    bool store(const cloud::Settings &settings);

    const cloud::Outside m_outside;
    const std::shared_ptr<cloud::Session> m_session;
    std::stop_source m_stop;
    std::stop_source m_signInStop;

    QString m_page = u"loading"_s;
    QString m_signInState = u"idle"_s;
    cloud::SignInCode m_code;
    QElapsedTimer m_spinner;
    std::optional<cloud::Account> m_account;
    bool m_busy = false;
    QString m_busyText;

    cloud::BackupList *const m_backups;
    // The number of backups on the server that match the search
    int m_total = 0;
    bool m_loadingMore = false;
    QString m_search;
    QString m_emptyMessage;

    cloud::Settings m_settings = cloud::Settings::load();
    Info m_info;
    // Must be the last member, because its threads use the other ones
    background::Tasks m_tasks;
};
