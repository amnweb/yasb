#pragma once

#include "services/glazewm/glazewm_connection.h"

#include <QtQmlIntegration/qqmlintegration.h>

// The active binding mode of GlazeWM. The names are empty if no mode is active.
class GlazewmBindingModes : public GlazewmConnection
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString name READ name NOTIFY bindingModeChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY bindingModeChanged)
    Q_PROPERTY(bool active READ active NOTIFY bindingModeChanged)

public:
    explicit GlazewmBindingModes(QObject *parent = nullptr);

    QString name() const { return m_name; }
    QString displayName() const { return m_displayName.isEmpty() ? m_name : m_displayName; }
    bool active() const { return !m_name.isEmpty(); }

    Q_INVOKABLE void enableBindingMode(const QString &name);
    // Disables the active binding mode
    Q_INVOKABLE void disableBindingMode();

Q_SIGNALS:
    void bindingModeChanged();

protected:
    void read(const QJsonObject &answer) override;

private:
    QString m_name;
    QString m_displayName;
};
