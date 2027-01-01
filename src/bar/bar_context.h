#pragma once

#include <QObject>
#include <QSet>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

class BarWindow;

// Properties and functions of the bar for its QML
class BarContext : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("BarContext is created by YASB")
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QObject *theme READ theme NOTIFY themeChanged)
    Q_PROPERTY(QString screenName READ screenName CONSTANT)
    Q_PROPERTY(QString edge READ edge CONSTANT)
    Q_PROPERTY(QVariantMap widgets READ widgets CONSTANT)
    Q_PROPERTY(bool autoHide READ autoHide WRITE setAutoHide NOTIFY autoHideChanged)

public:
    explicit BarContext(BarWindow *window);

    QString name() const;
    QObject *theme() const { return m_theme; }
    QString screenName() const;
    QString edge() const;
    // The widgets of each slot, as maps with name and url
    QVariantMap widgets() const { return m_widgets; }
    bool autoHide() const;
    void setAutoHide(bool enabled);

    Q_INVOKABLE void screenshot();
    Q_INVOKABLE void reload();
    Q_INVOKABLE void exit();

    // Loads the theme of the bar, or reloads it after its file has changed
    void updateTheme();
    const QSet<QString> &widgetKeys() const { return m_widgetKeys; }
    const QString &themeKey() const { return m_themeKey; }

Q_SIGNALS:
    void autoHideChanged();
    void themeChanged();

private:
    BarWindow *m_window;
    QVariantMap m_widgets;
    QSet<QString> m_widgetKeys;
    QObject *m_theme = nullptr;
    QString m_themeKey;
};
