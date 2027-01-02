#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The installed power plans and the active one, shared by all widgets
class PowerPlans : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // [{id, name}]
    Q_PROPERTY(QVariantList plans READ plans NOTIFY plansChanged)
    Q_PROPERTY(QString activeId READ activeId NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit PowerPlans(QObject *parent = nullptr);

    QVariantList plans() const { return m_plans; }
    QString activeId() const { return m_activeId; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void selectPlan(const QString &id);

Q_SIGNALS:
    void changed();
    void plansChanged();

private:
    struct Snapshot
    {
        QVariantList plans;
        QString activeId;
    };

    static Snapshot read();
    // Reads the plans on a background thread. If plan isn't empty, it is activated first.
    void ask(const QString &plan);
    void receive(const Snapshot &snapshot, const QString &error, const QString &requested);
    void watch();

    QVariantList m_plans;
    QString m_activeId;
    bool m_loading = false;
    QString m_error;
    // Another refresh was requested while loading. It is started afterwards.
    bool m_refreshPending = false;
    QString m_chosen;
};
