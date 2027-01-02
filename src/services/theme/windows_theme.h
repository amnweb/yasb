#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

// The light and dark mode of Windows for QML. Provides the current mode and can change it.
class WindowsTheme : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool dark READ dark NOTIFY darkChanged)

public:
    explicit WindowsTheme(QObject *parent = nullptr);

    bool dark() const { return m_dark; }

    // Changes the mode of apps and of the taskbar, like the Windows settings
    Q_INVOKABLE void setDark(bool dark);
    Q_INVOKABLE void toggle() { setDark(!m_dark); }

Q_SIGNALS:
    void darkChanged();

private:
    void update(bool dark);

    bool m_dark;
};
