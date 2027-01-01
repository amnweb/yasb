#pragma once

#include "services/glazewm/glazewm_connection.h"

#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The GlazeWM workspaces for a bar. It can also switch between them.
class GlazewmWorkspaceList : public GlazewmConnection
{
    Q_OBJECT
    QML_ELEMENT
    // The screen of the bar. If it is empty, the primary screen is used.
    Q_PROPERTY(QString screenName MEMBER m_screenName NOTIFY settingsChanged)
    // Only show the workspaces of this screen
    Q_PROPERTY(bool monitorExclusive MEMBER m_monitorExclusive NOTIFY settingsChanged)
    // Which workspaces show the icons of their windows: {enabledPopulated, enabledActive, enabledFocused, maxIcons,
    // hideDuplicates, hideFloating}. enabledFocused defaults to the value of enabledActive.
    Q_PROPERTY(QVariantMap appIcons MEMBER m_appIcons NOTIFY settingsChanged)
    // Sorted by name: {name, displayName, focused, displayed, windowCount, status, icons}. status is populated or
    // empty. For the visible workspace it starts with focused_ or active_. icons contains {hwnd, title, source}.
    Q_PROPERTY(QVariantList workspaces READ workspaces NOTIFY dataChanged)

public:
    explicit GlazewmWorkspaceList(QObject *parent = nullptr);

    QVariantList workspaces() const { return m_workspaces; }

    Q_INVOKABLE void activateWorkspace(const QString &name);
    // Switches to the previous workspace if delta is positive (scrolling up), otherwise to the next one
    Q_INVOKABLE void switchWorkspace(int delta);

    // Compares two names so that 2 comes before 10
    static bool isBefore(const QString &name, const QString &other);

Q_SIGNALS:
    void dataChanged();
    void settingsChanged();

protected:
    void read(const QJsonObject &answer) override;

private:
    void publish();
    bool showsIcons(const QString &status) const;

    QString m_screenName;
    bool m_monitorExclusive = true;
    QVariantMap m_appIcons;
    QJsonObject m_answer;
    QVariantList m_workspaces;
};
