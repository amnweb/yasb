#pragma once

#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

// Do Not Disturb in Windows
class DoNotDisturb : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // disabled, priority or alarms. unknown if Windows doesn't support it.
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool available READ available NOTIFY statusChanged)
    Q_PROPERTY(bool active READ active NOTIFY statusChanged)

public:
    explicit DoNotDisturb(QObject *parent = nullptr);

    QString status() const;
    bool available() const { return status() != u"unknown"_s; }
    bool active() const { return status() == u"priority"_s || status() == u"alarms"_s; }

    Q_INVOKABLE void setStatus(const QString &status);
    // Turns it on with the given status (priority or alarms), or off
    Q_INVOKABLE void toggle(const QString &status);
    Q_INVOKABLE void cycle();

Q_SIGNALS:
    void statusChanged();
};
