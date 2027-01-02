#pragma once

#include "services/brightness/display_list.h"

#include <QObject>
#include <QPointer>
#include <QTime>
#include <QWindow>
#include <QtQmlIntegration/qqmlintegration.h>

// The brightness of the display that contains a window, and the brightness and contrast of all displays YASB can
// control
class DisplayBrightness : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Usually the bar
    Q_PROPERTY(QObject *window READ window WRITE setWindow NOTIFY settingsChanged)
    // How often to read external monitors, in seconds. 0 turns this off. The value of the first widget is used.
    Q_PROPERTY(int pollInterval READ pollInterval WRITE setPollInterval NOTIFY settingsChanged)
    // From 0 to 100, or -1 if it is unknown or the display can't be controlled
    Q_PROPERTY(int brightness READ brightness NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(int monitor READ monitor NOTIFY changed)
    // [{monitor, name, subtitle, brightness, contrast}]. contrast is -1 if the display doesn't support it.
    Q_PROPERTY(DisplayList *displays READ displays CONSTANT)

public:
    explicit DisplayBrightness(QObject *parent = nullptr);

    QObject *window() const { return m_window; }
    void setWindow(QObject *window);
    int pollInterval() const { return m_pollInterval; }
    void setPollInterval(int seconds);
    int brightness() const;
    bool available() const { return brightness() >= 0; }
    int monitor() const { return m_monitor; }
    DisplayList *displays() { return &m_displays; }

    Q_INVOKABLE void setBrightness(int percent);
    Q_INVOKABLE void setDisplayBrightness(int display, int percent);
    Q_INVOKABLE void setDisplayContrast(int display, int percent);
    // Reads the external monitors again, because the user can change them with their own buttons
    Q_INVOKABLE void refresh();
    // Whether the current time is between two times (hh:mm). The range can include midnight.
    Q_INVOKABLE bool isNight(const QString &start, const QString &end);

    static bool isBetween(QTime now, QTime start, QTime end);

Q_SIGNALS:
    void changed();
    void settingsChanged();

private:
    void findMonitor();
    void update();

    QPointer<QWindow> m_window;
    int m_pollInterval = 60;
    int m_monitor = 0;
    DisplayList m_displays;
};
