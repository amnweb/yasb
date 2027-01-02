#pragma once

#include "bar/animator.h"
#include "bar/bar_content.h"
#include "bar/revisions.h"
#include "config/config.h"
#include "win/window/app_bar.h"
#include "win/window/composition.h"

#include <QQuickWindow>
#include <QSet>

#include <memory>

class AutoHide;
class QQmlEngine;

enum class BarAction { Show, Hide, Toggle };

// The window of a bar on one screen
class BarWindow : public QQuickWindow
{
    Q_OBJECT

public:
    BarWindow(QQmlEngine *engine, const QString &name, QScreen *screen, const BarConfig &config,
              const Revisions &revisions);
    ~BarWindow() override;

    const QString &name() const { return m_name; }
    const BarConfig &config() const { return m_config; }
    const Revisions &revisions() const { return m_revisions; }
    QQmlEngine *engine() const { return m_engine; }
    QScreen *targetScreen() const { return m_screen; }
    HWND handle() const { return m_handle; }
    // Only null if even YASB's default layout can't be loaded
    BarContent *content() const { return m_content.get(); }
    QQuickItem *item() const { return m_content ? m_content->item() : nullptr; }
    BarContext *context() const { return m_content ? m_content->context() : nullptr; }
    // The layout file from the config. If it can't be loaded, the bar shows the default layout instead.
    const QString &file() const { return m_file; }
    bool showsItsFile() const { return m_content && m_content->layout() == m_file; }

    void applyConfig(const BarConfig &config);
    // Reloads the bar if it uses one of the changed files, and returns whether it did. If only the theme has changed,
    // just the theme is replaced.
    bool reload(const QSet<QString> &changed);
    bool uses(const QSet<QString> &keys) const;
    bool widgetFilesChanged() const;

    void reposition();
    void showBar();
    void hideBar();
    void runAction(BarAction action);

    // Null if auto-hide is off
    AutoHide *autoHide() const { return m_autoHide.get(); }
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

private:
    void fitItem();
    void fitBackdrop();
    void showContent(std::unique_ptr<BarContent> content);
    // Loads the layout from the config, or the built-in one if the bar has no version of its layout to keep. Returns
    // false and the errors if nothing could be loaded.
    bool loadContent(QStringList &errors);
    bool rebuild();
    void updateMask();
    void warnAboutMissingSlots() const;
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
    QString m_file;
    std::unique_ptr<BarContent> m_content;
    HWND m_handle = nullptr;
    // How far the window extends beyond the bar to make room for the curves
    int m_overhang = 0;
    win::AppBar m_appBar;
    win::BackdropWindow *m_backdrop = nullptr;
    BarAnimator m_animator;
    std::unique_ptr<AutoHide> m_autoHide;
    bool m_followsMaximized = false;
    bool m_hasMaximized = false;
    // Whether auto-hide was already on before a window was maximized
    bool m_hadAutoHide = false;
};
