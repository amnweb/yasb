#pragma once

#include "bar/revisions.h"
#include "bar/widget_hotkeys.h"
#include "config/config.h"

#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <memory>
#include <vector>

class BarWindow;
enum class BarAction;
class QQmlEngine;
class QScreen;

// Creates the bars for all screens from the config, and rebuilds them when the config or their QML files change
class BarManager : public QObject
{
    Q_OBJECT

public:
    BarManager(const YasbConfig &config, QQmlEngine *engine);
    ~BarManager() override;

    void createBars();
    QList<BarWindow *> bars() const;
    QQmlEngine *engine() const { return m_engine; }
    WidgetHotkeys &hotkeys() { return m_hotkeys; }

    // Whether the bars use this QML file. This is true for the widgets folder and for the layouts and themes in
    // config.yaml. Other QML files in the config folder are ignored.
    bool usesFile(const QString &path) const;
    // The paths of the layouts and themes in config.yaml, even if the files don't exist
    QStringList namedFiles() const;

    void reloadConfig();
    void fileChanged(const QString &path);
    // Shows, hides or toggles all bars, or only the bars on one screen
    void runAction(BarAction action, const QString &screen);

    // The monitors that were assigned to a different display device. Monitors that were connected or disconnected are
    // not included.
    static QStringList movedMonitors(const QMap<QString, QString> &before, const QMap<QString, QString> &after);

Q_SIGNALS:
    void configApplied();

private:
    void applyConfig(const YasbConfig &config);
    void finishLoading();
    void closeBars();
    void reloadFiles();
    void reportWidgetErrors() const;
    void reportUnusableWidgets() const;
    void reportMissingSlots() const;
    QStringList compileErrors(const QUrl &url) const;
    void screensChanged(const QString &reason);
    void checkMonitors();

    YasbConfig m_config;
    QQmlEngine *m_engine;
    std::vector<std::unique_ptr<BarWindow>> m_bars;
    Revisions m_revisions;
    WidgetHotkeys m_hotkeys;
    QSet<QString> m_changedFiles;
    QTimer m_reloadFiles;
    QTimer m_pageOut;
    QTimer m_checkMonitors;
    QMap<QString, QString> m_monitors;
    bool m_restarting = false;
};
