#pragma once

#include "win/windows.h"

#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// The keyboard layout of the active window and the list of installed layouts. It can also switch the layout.
class KeyboardLanguage : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // How often to check the layout and Caps Lock, in milliseconds
    Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval NOTIFY updateIntervalChanged)
    // {language_code, iso_language_code, country_code, full_name, native_country_name, native_lang_name, layout_name,
    //  full_layout_name, layout_country_name}
    Q_PROPERTY(QVariantMap language READ language NOTIFY languageChanged)
    Q_PROPERTY(bool capsLock READ capsLock NOTIFY capsLockChanged)
    // [{id, name, code, layout, current}], sorted by name
    Q_PROPERTY(QVariantList layouts READ layouts NOTIFY layoutsChanged)

public:
    explicit KeyboardLanguage(QObject *parent = nullptr);

    int updateInterval() const { return m_timer.interval(); }
    void setUpdateInterval(int interval);
    QVariantMap language() const { return m_language; }
    bool capsLock() const { return m_capsLock; }
    QVariantList layouts() const { return m_layouts; }

    Q_INVOKABLE void refresh();
    // Call this before a menu takes the focus. activate() changes the layout of the window that is active now.
    Q_INVOKABLE void rememberWindow();
    Q_INVOKABLE void activate(const QString &id);

    static QVariantMap describe(HKL layout);
    // The registry name of the layout, for example 00000409. This doesn't activate the layout.
    static QString registryName(HKL layout);

Q_SIGNALS:
    void languageChanged();
    void capsLockChanged();
    void layoutsChanged();
    void updateIntervalChanged();

private:
    void setLayout(HKL layout);
    void readLayouts();

    QTimer m_timer;
    HKL m_layout = nullptr;
    QVariantMap m_language;
    bool m_capsLock = false;
    QList<HKL> m_installed;
    QVariantList m_layouts;
    HWND m_target = nullptr;
};
