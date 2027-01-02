#pragma once

#include "services/windows/open_window.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

// Provides the active window for a widget. It doesn't change when YASB or a part of Windows gets the focus.
class ActiveWindowTracker : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // If monitorExclusive is set, only windows on this screen are used
    Q_PROPERTY(QString screenName MEMBER m_screenName NOTIFY settingsChanged)
    Q_PROPERTY(bool monitorExclusive MEMBER m_monitorExclusive NOTIFY settingsChanged)
    // Text with placeholders for the window, for example {win[title]} and {win[process][name]}
    Q_PROPERTY(QString label MEMBER m_label NOTIFY settingsChanged)
    Q_PROPERTY(QString alternateLabel MEMBER m_alternateLabel NOTIFY settingsChanged)
    Q_PROPERTY(QString noWindowLabel MEMBER m_noWindowLabel NOTIFY settingsChanged)
    Q_PROPERTY(bool showAlternate MEMBER m_showAlternate NOTIFY settingsChanged)
    // Maximum length of the title and the text that is added if it is longer. 0 for no limit.
    Q_PROPERTY(int maxLength MEMBER m_maxLength NOTIFY settingsChanged)
    Q_PROPERTY(QString ellipsis MEMBER m_ellipsis NOTIFY settingsChanged)
    // Rules for the title and names, as {pattern, replacement, case}. case is lower, upper, title or capitalize.
    Q_PROPERTY(QVariantList rewrite MEMBER m_rewrite NOTIFY settingsChanged)
    // Ignores windows with exactly this title, class or process
    Q_PROPERTY(QStringList ignoreTitles MEMBER m_ignoreTitles NOTIFY settingsChanged)
    Q_PROPERTY(QStringList ignoreClasses MEMBER m_ignoreClasses NOTIFY settingsChanged)
    Q_PROPERTY(QStringList ignoreProcesses MEMBER m_ignoreProcesses NOTIFY settingsChanged)
    Q_PROPERTY(bool hasWindow READ hasWindow NOTIFY windowChanged)
    Q_PROPERTY(QString text READ text NOTIFY windowChanged)
    Q_PROPERTY(QString icon READ icon NOTIFY windowChanged)
    // {hwnd, title, class_name, process: {name, pid, path}, app_name, monitor}. Empty if there is no window.
    Q_PROPERTY(QVariantMap window READ window NOTIFY windowChanged)

public:
    explicit ActiveWindowTracker(QObject *parent = nullptr);

    bool hasWindow() const { return m_window.has_value(); }
    QString text() const { return m_text; }
    QString icon() const;
    QVariantMap window() const;

    Q_INVOKABLE void toggleLabel();

    // Applies all matching rules to the text
    static QString rewritten(const QString &text, const QVariantList &rules);

Q_SIGNALS:
    void settingsChanged();
    void windowChanged();

private:
    struct Window
    {
        OpenWindow open;
        // The displayed title after the rules were applied
        QString title;
        QString process;
        QString appName;
    };

    void shellMessage(int code, HWND window);
    void focused(HWND window);
    void renamed(HWND window);
    // Called when a window was closed, minimized or hidden
    void gone(HWND window);
    bool isShown(HWND window) const { return m_window && m_window->open.handle == window; }
    QString appName(const OpenWindow &open);
    void show(const std::optional<Window> &window);

    QString m_screenName;
    bool m_monitorExclusive = true;
    QString m_label = u"{win[title]}"_s;
    QString m_alternateLabel = u"[class_name='{win[class_name]}' exe='{win[process][name]}' hwnd={win[hwnd]}]"_s;
    QString m_noWindowLabel;
    bool m_showAlternate = false;
    int m_maxLength = 0;
    QString m_ellipsis = u"..."_s;
    QVariantList m_rewrite;
    QStringList m_ignoreTitles;
    QStringList m_ignoreClasses;
    QStringList m_ignoreProcesses;

    std::optional<Window> m_window;
    QString m_text;
    // The key is the ID of the app, or its process and program
    QHash<QString, QString> m_appNames;
    QTimer m_evaluate;
    QTimer m_renamed;
    QElapsedTimer m_lastRename;
};
