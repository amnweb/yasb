#pragma once

#include "updater/outside.h"

#include <QObject>
#include <QTimer>

#include <optional>

// Checks for a new version of YASB every hour and notifies the user once about each version
class UpdateCheck : public QObject
{
    Q_OBJECT

public:
    explicit UpdateCheck(updater::Outside outside = {}, QObject *parent = nullptr);

    // Checks immediately and then every hour. Does nothing if YASB can't be updated.
    void start();
    // Does nothing if the last check was less than an hour ago. The time of the last check is saved, so restarting YASB
    // doesn't start another one.
    void check();
    // Opens the update window. If no new version is known yet, this checks for one first.
    void open();

    const updater::Outside &outside() const { return m_outside; }
    // The new version if one was found
    const std::optional<updater::Release> &release() const { return m_release; }

Q_SIGNALS:
    void found();
    void openRequested(const updater::Release &release);

private:
    void look(std::function<void()> done);

    const updater::Outside m_outside;
    std::optional<updater::Release> m_release;
    QTimer m_timer;
    bool m_looking = false;
    // open() was called during a check
    bool m_opens = false;
};
