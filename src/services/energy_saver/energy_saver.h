#pragma once

#include <QObject>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

// Energy Saver, shared by all widgets. It was called Battery Saver before Windows 11 24H2.
class EnergySaver : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)

public:
    explicit EnergySaver(QObject *parent = nullptr);

    bool active() const { return m_active; }
    Q_INVOKABLE void setActive(bool active);

    // The override for Windows. Only override the state if Windows would choose a different one. Otherwise Energy Saver
    // would no longer turn on automatically when the battery is low.
    enum class Override : quint32 { Off, On, Automatic };
    static Override overrideFor(bool active, bool onBattery, int charge, int threshold);

Q_SIGNALS:
    void activeChanged();

private:
    void read();

    bool m_active = false;
    QTimer m_timer;
};
