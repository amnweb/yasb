#pragma once

#include <QString>
#include <QUrl>
#include <QUuid>

#include <functional>

class QObject;

namespace win {

inline constexpr char APP_ID[] = "YASB.YetAnotherStatusBar";
// The COM class that is called when the user clicks a notification. The installer registers it.
inline constexpr char TOAST_ACTIVATOR[] = "24B95123-2CD6-414B-9C51-3ED187712BFC";

struct Toast
{
    QString title;
    QString message;
    // The name of the action for a click, see onToast(). button adds a button for the same action.
    QString action = {};
    QString button = {};
    // A link that is opened by a click. For programs that may have exited by then.
    QUrl link = {};
};

// Whether the app ID of YASB is registered in Windows, which is only done by the installer
bool isAppRegistered();

// Shows a notification with the name and icon of YASB
void showToast(const Toast &toast);

// Calls handler on the GUI thread when a notification with this action is clicked, also in the notification center.
// This ends when owner is destroyed. If YASB isn't running, a click starts it.
void onToast(const QString &action, QObject *owner, std::function<void()> handler);
// The COM class for clicks on notifications. Must be set before the first call of onToast. Tests use their own class,
// because otherwise Windows could send the clicks to a running YASB.
void setToastActivator(const QUuid &id);

} // namespace win
