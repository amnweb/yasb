#pragma once

#include "services/updates/update_source.h"

#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// The available updates of Windows, winget and Scoop for a widget
class AvailableUpdates : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Whether to check this source
    Q_PROPERTY(bool windowsUpdate MEMBER m_windowsUpdate WRITE setWindowsUpdate NOTIFY settingsChanged)
    Q_PROPERTY(bool winget MEMBER m_winget WRITE setWinget NOTIFY settingsChanged)
    Q_PROPERTY(bool scoop MEMBER m_scoop WRITE setScoop NOTIFY settingsChanged)
    // In milliseconds, up to 7 days. The minimum is 30 minutes for Windows and 10 minutes for the others.
    Q_PROPERTY(int windowsInterval MEMBER m_windowsInterval WRITE setWindowsInterval NOTIFY settingsChanged)
    Q_PROPERTY(int packageInterval MEMBER m_packageInterval WRITE setPackageInterval NOTIFY settingsChanged)
    // Hides updates whose name or ID contains one of these texts, ignoring case
    Q_PROPERTY(QStringList exclude MEMBER m_exclude WRITE setExclude NOTIFY settingsChanged)

    // {id, name, installed, checking, installing, error, checked, count}
    Q_PROPERTY(QVariantList sources READ sources NOTIFY updatesChanged)
    // {source, id, name, installedVersion, availableVersion} and additional values that depend on the source
    Q_PROPERTY(QVariantList updates READ updates NOTIFY updatesChanged)
    Q_PROPERTY(int count READ count NOTIFY updatesChanged)
    // Whether Windows needs a restart to finish installing updates
    Q_PROPERTY(bool restartRequired READ restartRequired NOTIFY updatesChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY updatesChanged)
    // The time of the last check of any source. Invalid if there was none.
    Q_PROPERTY(QDateTime checked READ checked NOTIFY updatesChanged)
    // {source, id, name, version}
    Q_PROPERTY(QVariantList skipped READ skipped NOTIFY updatesChanged)

public:
    explicit AvailableUpdates(QObject *parent = nullptr);

    void setWindowsUpdate(bool on);
    void setWinget(bool on);
    void setScoop(bool on);
    void setWindowsInterval(int interval);
    void setPackageInterval(int interval);
    void setExclude(const QStringList &words);

    QVariantList sources() const { return m_shown.sources; }
    QVariantList updates() const { return m_shown.updates; }
    int count() const { return int(m_shown.updates.size()); }
    bool restartRequired() const { return m_shown.restartRequired; }
    bool checking() const { return m_shown.checking; }
    QDateTime checked() const { return m_shown.checked; }
    QVariantList skipped() const { return m_shown.skipped; }

    // Checks a source immediately, or all sources if it is empty
    Q_INVOKABLE void check(const QString &source);
    // Installs updates in a terminal. For Windows updates, this opens the Windows settings.
    Q_INVOKABLE void install(const QString &source, const QStringList &ids);
    // Hides this version of the update
    Q_INVOKABLE void skip(const QString &source, const QString &id);
    Q_INVOKABLE void restore(const QString &source, const QString &id);

Q_SIGNALS:
    void settingsChanged();
    void updatesChanged();

private:
    struct Shown
    {
        QVariantList sources;
        QVariantList updates;
        bool restartRequired = false;
        bool checking = false;
        QDateTime checked;
        QVariantList skipped;

        bool operator==(const Shown &) const = default;
    };

    template<typename T>
    bool change(T &setting, const T &value);
    void join();
    void publish();
    UpdateSource *find(const QString &source) const;

    bool m_windowsUpdate = true;
    bool m_winget = true;
    bool m_scoop = true;
    int m_windowsInterval = 86'400'000;
    int m_packageInterval = 14'400'000;
    QStringList m_exclude;

    QTimer m_join;
    // In the order they are shown
    QList<std::shared_ptr<UpdateSource>> m_sources;
    Shown m_shown;
};
