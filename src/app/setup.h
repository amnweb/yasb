#pragma once

#include "app/setup_files.h"

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

class QQmlEngine;

// The backend of the welcome window. It is shown if config.yaml is missing or was made for YASB 2. Clicking Finish
// writes the config and emits finished. Closing the window before that exits YASB.
class Setup : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Setup is created by YASB")
    Q_PROPERTY(bool upgrade READ upgrade CONSTANT)
    Q_PROPERTY(QString configFolder READ configFolder CONSTANT)
    Q_PROPERTY(bool iconFontMissing READ iconFontMissing CONSTANT)
    Q_PROPERTY(bool backdropSupported READ backdropSupported CONSTANT)
    Q_PROPERTY(bool canAutostart READ canAutostart CONSTANT)
    Q_PROPERTY(bool canCheckForUpdates READ canCheckForUpdates CONSTANT)
    Q_PROPERTY(QString iconUrl READ iconUrl CONSTANT)
    Q_PROPERTY(QString docsUrl READ docsUrl CONSTANT)
    Q_PROPERTY(QString cloudUrl READ cloudUrl CONSTANT)
    Q_PROPERTY(QString iconFontUrl READ iconFontUrl CONSTANT)
    Q_PROPERTY(QString themeName READ themeName CONSTANT)
    Q_PROPERTY(QVariantMap manifests READ manifests CONSTANT)

public:
    explicit Setup(setupfiles::Reason reason, QObject *parent = nullptr);

    // Opens the window, which takes ownership of this object. Returns false if it can't be opened.
    bool show(QQmlEngine *engine);

    bool upgrade() const { return m_reason == setupfiles::Reason::Upgrade; }
    QString configFolder() const;
    bool iconFontMissing() const { return m_iconFontMissing; }
    bool backdropSupported() const;
    bool canAutostart() const { return true; }
    bool canCheckForUpdates() const;
    QString iconUrl() const;
    QString docsUrl() const;
    QString cloudUrl() const;
    QString iconFontUrl() const { return u"https://aka.ms/SegoeFluentIcons"_s; }
    QString themeName() const;
    QVariantMap manifests() const;

    // Writes the config files. Returns the error, or an empty string on success.
    Q_INVOKABLE QString finish(const QVariantMap &choices);
    Q_INVOKABLE void open(const QString &url);
    Q_INVOKABLE void restart();
    Q_INVOKABLE void quit();

Q_SIGNALS:
    void finished();

private:
    setupfiles::Reason m_reason;
    bool m_iconFontMissing;
    bool m_done = false;
};
