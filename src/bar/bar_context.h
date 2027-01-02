#pragma once

#include <QObject>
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
    void setTheme(QObject *theme);
    QString screenName() const;
    QString edge() const;
    // The widgets of each slot, as maps with name and url
    QVariantMap widgets() const { return m_widgets; }
    void setWidgets(const QVariantMap &widgets) { m_widgets = widgets; }
    bool autoHide() const;
    void setAutoHide(bool enabled);

    Q_INVOKABLE void reload();
    Q_INVOKABLE void exit();

Q_SIGNALS:
    void autoHideChanged();
    void themeChanged();

private:
    BarWindow *m_window;
    QVariantMap m_widgets;
    QObject *m_theme = nullptr;
};
