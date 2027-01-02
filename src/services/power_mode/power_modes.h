#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The Windows power modes for battery and plugged in, shared by all widgets. They are only available with the balanced
// power plan.
class PowerModes : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // [{id, name}] with efficiency, balanced and performance
    Q_PROPERTY(QVariantList modes READ modes CONSTANT)
    Q_PROPERTY(QString acModeId READ acModeId NOTIFY changed)
    Q_PROPERTY(QString dcModeId READ dcModeId NOTIFY changed)
    Q_PROPERTY(bool supported READ supported NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit PowerModes(QObject *parent = nullptr);

    QVariantList modes() const;
    QString acModeId() const { return m_state.ac; }
    QString dcModeId() const { return m_state.dc; }
    bool supported() const { return m_state.supported; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    // source is ac or dc
    Q_INVOKABLE void setMode(const QString &id, const QString &source);

Q_SIGNALS:
    void changed();

private:
    struct State
    {
        bool supported = false;
        QString ac;
        QString dc;
    };

    static State read();
    // Reads the modes on a background thread. If mode isn't empty, it is set first.
    void ask(const QString &mode, const QString &source);

    State m_state;
    bool m_loading = false;
    QString m_error;
};
