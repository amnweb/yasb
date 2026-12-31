#pragma once

#include <QString>

#include <functional>

// Shows an alert with a sound and replaces an open one with the same title. closed is called when the user closes it.
void showAlert(const QString &title, const QString &message, const QString &details = {},
               std::function<void()> closed = {});

// Closes all alerts and deletes their engines immediately
void closeAlerts();

// Shows an alert and blocks until the user closes it. For errors that prevent YASB from running.
void showFatalAlert(const QString &title, const QString &message, const QString &details);
