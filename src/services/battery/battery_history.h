#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The battery history of the last hours. It is loaded when the object is created, when a property changes and by
// refresh().
class BatteryHistory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Up to one week
    Q_PROPERTY(int hours READ hours WRITE setHours NOTIFY hoursChanged)
    // Whether to include energy used while plugged in. The Windows settings only show the usage on battery.
    Q_PROPERTY(bool includePluggedIn READ includePluggedIn WRITE setIncludePluggedIn NOTIFY includePluggedInChanged)
    // [{stamp, percent, pluggedIn, state: active, standby or off}], from oldest to newest
    Q_PROPERTY(QVariantList levels READ levels NOTIFY levelsChanged)
    // [{name, percent, icon}], sorted by percent in descending order
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
    // Increases when icons have finished loading. It is added to the icon URLs, so that QML requests them again.
    Q_PROPERTY(int iconRevision READ iconRevision NOTIFY iconsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)

public:
    explicit BatteryHistory(QObject *parent = nullptr);

    int hours() const { return m_hours; }
    void setHours(int hours);
    bool includePluggedIn() const { return m_includePluggedIn; }
    void setIncludePluggedIn(bool include);
    QVariantList levels() const { return m_levels; }
    QVariantList apps() const { return m_apps; }
    int iconRevision() const;
    bool loading() const { return m_pending > 0; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void hoursChanged();
    void includePluggedInChanged();
    void levelsChanged();
    void appsChanged();
    void stateChanged();
    void iconsChanged();

private:
    void read();
    void ask(const QString &question, const std::function<QVariantList()> &read,
             void (BatteryHistory::*show)(const QVariantList &));
    void showLevels(const QVariantList &levels);
    void showApps(const QVariantList &apps);

    int m_hours = 24;
    bool m_includePluggedIn = false;
    QVariantList m_levels;
    QVariantList m_apps;
    QString m_error;
    // The number of results that are still missing: the levels and the apps. Results of earlier requests are ignored.
    int m_pending = 2;
    int m_request = 0;
    // Delays the first request until QML has set the properties
    QTimer m_start;
};
