#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

// A global hotkey in a widget file. It is registered whenever the bars are loaded.
class Hotkey : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString keys READ keys WRITE setKeys NOTIFY keysChanged)
    // active is the screen with the active window, cursor the screen with the mouse, and primary the primary screen
    Q_PROPERTY(QString screen READ screen WRITE setScreen NOTIFY screenChanged)

public:
    using QObject::QObject;

    QString keys() const { return m_keys; }
    void setKeys(const QString &keys)
    {
        if (keys == m_keys)
            return;
        m_keys = keys;
        emit keysChanged();
    }

    QString screen() const { return m_screen; }
    void setScreen(const QString &screen)
    {
        if (screen == m_screen)
            return;
        m_screen = screen;
        emit screenChanged();
    }

Q_SIGNALS:
    // screenName is the screen that was chosen by `screen`. It can be one without a bar.
    void activated(const QString &screenName);
    void keysChanged();
    void screenChanged();

private:
    QString m_keys;
    QString m_screen = u"active"_s;
};
