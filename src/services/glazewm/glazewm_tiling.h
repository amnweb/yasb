#pragma once

#include "services/glazewm/glazewm_connection.h"

#include <QtQmlIntegration/qqmlintegration.h>

// The direction where GlazeWM places the next window: horizontal or vertical. Empty while there is no connection.
class GlazewmTiling : public GlazewmConnection
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString direction READ direction NOTIFY directionChanged)

public:
    explicit GlazewmTiling(QObject *parent = nullptr);

    QString direction() const { return m_direction; }

    Q_INVOKABLE void toggleTilingDirection();

Q_SIGNALS:
    void directionChanged();

protected:
    void read(const QJsonObject &answer) override;

private:
    QString m_direction;
};
