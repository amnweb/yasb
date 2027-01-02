#pragma once

#include "bar/bar_context.h"
#include "win/window/composition.h"

#include <QQuickItem>
#include <QScopedPointer>
#include <QSet>

#include <memory>
#include <optional>

class BarWindow;
struct BarConfig;

// What a bar shows: its layout with the theme and the widgets
class BarContent : public QObject
{
    Q_OBJECT

public:
    static QString builtinLayout();
    // The files from the config, even if they don't exist. The theme is empty for the default theme.
    static QString layoutFile(const BarConfig &config);
    static QString themeFile(const BarConfig &config);

    // Returns null and the errors if the layout can't be loaded
    static std::unique_ptr<BarContent> load(BarWindow *bar, const QString &layout, QStringList &errors);
    ~BarContent() override;

    const QString &layout() const { return m_layout; }
    QQuickItem *item() const { return m_item.get(); }
    BarContext *context() { return &m_context; }

    // Loads the theme of the bar, or reloads it after its file has changed
    void loadTheme();
    bool usesTheme(const QSet<QString> &keys) const { return keys.contains(m_themeKey); }
    bool usesWidget(const QSet<QString> &keys) const { return keys.intersects(m_widgetKeys); }
    // Whether the config now finds other files for the widgets
    bool widgetFilesChanged() const;

    QStringList slotNames() const;
    // The length that the widgets need
    int length() const;
    // The radius of the curves at the ends of the bar. Only some layouts have it.
    std::optional<qreal> edgeRadius() const;
    // The areas with blur, or nothing if the layout has invalid ones
    std::optional<QList<win::BackdropShape>> backdropShapes() const;
    QString backdropPath() const;
    bool readsMaximizedWindow() const;
    void setHasMaximizedWindow(bool maximized);

Q_SIGNALS:
    void lengthChanged();
    void edgeRadiusChanged();
    void backdropChanged();

private:
    BarContent(BarWindow *bar, const QString &layout);
    QStringList loadLayout();

    BarWindow *m_bar;
    QString m_layout;
    QString m_themeKey;
    QSet<QString> m_widgetKeys;
    // Deleted in reverse order, because the layout uses the context and the theme
    std::unique_ptr<QObject, QScopedPointerDeleteLater> m_theme;
    BarContext m_context;
    std::unique_ptr<QQuickItem> m_item;
};
