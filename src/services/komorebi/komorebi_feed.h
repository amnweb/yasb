#pragma once

#include "services/komorebi/komorebi_listener.h"

#include <QObject>
#include <QTimer>

// The state of komorebi, shared by all widgets
class KomorebiFeed : public QObject
{
    Q_OBJECT

public:
    // There is only one feed, so all users have the same key, see services/common/shared.h
    explicit KomorebiFeed(int key);

    // Empty while komorebi isn't running
    const std::optional<QJsonObject> &state() const { return m_state; }
    void focus(int monitor, int workspace);

    // Only affects new instances
    static void setCommands(const KomorebiCommands &commands);

Q_SIGNALS:
    void changed();

private:
    void receive(const std::optional<QJsonObject> &state);
    void sendFocus();

    std::optional<QJsonObject> m_state;
    std::optional<std::pair<int, int>> m_asked;
    bool m_focusing = false;
    QTimer m_publish;
    std::unique_ptr<KomorebiListener> m_listener;
};
