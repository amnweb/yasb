#pragma once

#include "updater/outside.h"

#include <QObject>
#include <QTimer>
#include <QVariant>
#include <QtQmlIntegration/qqmlintegration.h>

// The backend of the About window
class About : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("About is created by YASB")
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString releaseUrl READ releaseUrl CONSTANT)
    Q_PROPERTY(QString releaseLabel READ releaseLabel CONSTANT)
    Q_PROPERTY(QString githubUrl READ githubUrl CONSTANT)
    Q_PROPERTY(QString siteUrl READ siteUrl CONSTANT)
    Q_PROPERTY(QString docSiteUrl READ docSiteUrl CONSTANT)
    Q_PROPERTY(QString iconUrl READ iconUrl CONSTANT)
    Q_PROPERTY(QString unsupportedReason READ unsupportedReason CONSTANT)
    // idle, checking, available, latest, failed or unsupported
    Q_PROPERTY(QString updateState READ updateState NOTIFY stateChanged)

public:
    explicit About(updater::Outside outside = {}, QObject *parent = nullptr);

    QString version() const;
    QString releaseUrl() const;
    QString releaseLabel() const;
    QString githubUrl() const;
    QString siteUrl() const;
    QString docSiteUrl() const;
    QString iconUrl() const;
    QString unsupportedReason() const;
    QString updateState() const { return m_state; }

    Q_INVOKABLE void open(const QString &url);
    Q_INVOKABLE void openConfig();
    // Checks for updates. If an update has already been found, this requests the update window instead.
    Q_INVOKABLE void checkForUpdates();

Q_SIGNALS:
    void stateChanged();
    // The argument is an updater::Release
    void updateRequested(const QVariant &release);

private:
    void setState(const QString &state);

    const updater::Outside m_outside;
    QString m_state;
    std::optional<updater::Release> m_release;
    // Resets the state to idle after the user had time to read the result
    QTimer m_reset;
};
