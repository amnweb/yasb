#pragma once

#include "services/glazewm/glazewm_client.h"

#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// The base class of the GlazeWM types for QML. All objects with the same query share one connection.
class GlazewmConnection : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString serverUri MEMBER m_serverUri NOTIFY serverUriChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectionChanged)

public:
    bool connected() const { return m_connected; }

Q_SIGNALS:
    void connectionChanged();
    void serverUriChanged();

protected:
    // The parameters are described in GlazewmClient::Key
    GlazewmConnection(const QString &events, const QString &question, QObject *parent);

    // Called with the response of GlazeWM. It is empty while there is no connection.
    virtual void read(const QJsonObject &answer) = 0;
    void command(const QString &command);

private:
    void start();
    void updateConnected();

    QString m_serverUri = u"ws://localhost:6123"_s;
    QString m_events;
    QString m_question;
    std::shared_ptr<GlazewmClient> m_client;
    bool m_connected = false;
    QTimer m_start;
};
