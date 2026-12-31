#pragma once

#include "bar/animator.h"
#include "bar/revisions.h"
#include "config/config.h"
#include "win/window/app_bar.h"
#include "win/window/composition.h"

#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>

class AutoHide;
class BarContext;
class QQmlEngine;

// The window of a bar on one screen
class BarWindow : public QQuickWindow
{
    Q_OBJECT

public:
    BarWindow(QQmlEngine *engine, const QString &name, QScreen *screen, const BarConfig &config,
              const Revisions &revisions);
    ~BarWindow() override;

    static QString builtinFile();

    const QString &name() const { return m_name; }
    const BarConfig &config() const { return m_config; }
    const Revisions &revisions() const { return m_revisions; }
    QQmlEngine *engine() const { return m_engine; }
    QScreen *targetScreen() const { return m_screen; }
    HWND handle() const { return m_handle; }
    BarContext *context() const { return m_context; }
    // The root item of the bar. Only null if even YASB's default layout can't be loaded.
    QQuickItem *item() const { return m_item; }
    // The layout file from the config. If it can't be loaded, the bar shows the default layout instead.
    const QString &file() const { return m_file; }
    bool showsItsFile() const { return m_item && m_shownFile == m_file; }

    void applyConfig(const BarConfig &config);
    // Reloads the bar if it uses one of the changed files, and returns whether it did. If only the theme has changed,
    // just the theme is replaced.
    bool reload(const QSet<QString> &changed);
    bool uses(const QSet<QString> &keys) const;
    bool widgetFilesChanged() const;

    void reposition();
    void showBar();
    void hideBar();
    // Runs the show, hide or toggle command of yasbc
    void runAction(const QString &action);
    void saveScreenshot();

    // Null if auto-hide is off
    AutoHide *autoHide() const { return m_autoHide; }
    void setAutoHide(bool enabled);

    bool hidesOnFullscreen() const { return m_config.hideOnFullscreen && m_config.alwaysOnTop; }
    bool hasAppBar() const { return m_appBar.isAdded(); }
    void updateAppBar();
    void removeAppBar();
    void reclaimSpace();

Q_SIGNALS:
    // Emitted when the bar is clicked, with the position in the window. Clicking the bar doesn't change the focus, so
    // popups that close when they lose focus need this signal.
    void pressed(const QPointF &position);

protected:
    void mousePressEvent(QMouseEvent *event) override;

private Q_SLOTS:
    void fitItem();
    void fitBackdrop();
    void repositionForEdge() { reposition(); }

private:
    struct Created
    {
        QQuickItem *item = nullptr;
        BarContext *context = nullptr;
        QStringList errors;
    };

    Created create(const QString &path);
    void showItem(const Created &created, const QString &path);
    void loadFirst();
    bool rebuild();
    void updateFile();
    void updateMask();
    void warnAboutMissingSlots() const;
    int contentLength() const;
    bool fitsContent() const;
    int edgeOverhang(const QRect &bar, const QRect &screen) const;
    void screenChanged();
    void followMaximized();
    void maximizedChanged();

    QQmlEngine *m_engine;
    QString m_name;
    QScreen *m_screen;
    BarConfig m_config;
    const Revisions &m_revisions;
    QTimer m_trim;
    QString m_file;
    QString m_shownFile;
    QPointer<QQuickItem> m_item;
    BarContext *m_context = nullptr;
    HWND m_handle = nullptr;
    // How far the window extends beyond the bar to make room for the curves
    int m_overhang = 0;
    win::AppBar m_appBar;
    win::BackdropWindow *m_backdrop = nullptr;
    BarAnimator *m_animator = nullptr;
    AutoHide *m_autoHide = nullptr;
    bool m_followsMaximized = false;
    bool m_hasMaximized = false;
    bool m_hidByItself = false;
};
