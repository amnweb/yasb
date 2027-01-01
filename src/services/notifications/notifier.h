#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

// Lets widgets show notifications and play sounds. Notifier.toast("Pomodoro", "Time for a break") shows a notification.
// Notifier.playSound() plays the default sound and Notifier.playSound(Qt.resolvedUrl("ding.wav")) a WAV file next to
// the widget. Notifier.stopSound() stops it.
class Notifier : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    Q_INVOKABLE void toast(const QString &title, const QString &message);
    // Plays a WAV file from a path or file URL. Without a source, it plays the notification sound of YASB.
    Q_INVOKABLE void playSound(const QString &source = {});
    Q_INVOKABLE void stopSound();

    // Same as playSound(), but returns whether it was successful
    static bool play(const QString &source);
};
