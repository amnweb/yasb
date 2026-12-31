#include "bar/bar_context.h"

#include "app/alerts.h"
#include "app/lifecycle.h"
#include "bar/bar_window.h"
#include "bar/themes.h"
#include "config/widget_files.h"
#include "core/paths.h"

#include <QTimer>

// Gives the menu that requested the screenshot time to disappear
constexpr int SCREENSHOT_DELAY = 200;

BarContext::BarContext(BarWindow *window)
    : QObject(window)
    , m_window(window)
{
    const auto files = widgets::ofBar(window->config());
    for (auto slot = files.cbegin(); slot != files.cend(); ++slot) {
        QVariantList entries;
        for (const WidgetFile &file : slot.value()) {
            m_widgetKeys.insert(paths::key(file.path));
            entries.append(
                QVariantMap{{u"name"_s, file.name}, {u"url"_s, window->revisions().url(file.path).toString()}});
        }
        m_widgets.insert(slot.key(), entries);
    }
    updateTheme();
}

void BarContext::updateTheme()
{
    QObject *const shown = m_theme;
    const themes::Loaded loaded = themes::load(m_window->engine(), m_window->revisions(), m_window->config().theme,
                                               this);
    m_theme = loaded.theme;
    m_themeKey = loaded.key;
    if (!loaded.error.isEmpty()) {
        qCritical().noquote() << u"Bar %1 uses the default theme, its theme could not load: %2"_s.arg(name(),
                                                                                                      loaded.error);
        showAlert(u"Failed to load the theme of bar '%1'"_s.arg(name()), u"The bar uses the default theme instead."_s,
                  loaded.error);
    }
    if (shown != nullptr) {
        emit themeChanged();
        shown->deleteLater();
    }
}

QString BarContext::name() const
{
    return m_window->name();
}

QString BarContext::screenName() const
{
    return m_window->targetScreen()->name();
}

QString BarContext::edge() const
{
    return m_window->config().edge;
}

bool BarContext::autoHide() const
{
    return m_window->autoHide() != nullptr;
}

void BarContext::setAutoHide(bool enabled)
{
    m_window->setAutoHide(enabled);
}

void BarContext::screenshot()
{
    QTimer::singleShot(SCREENSHOT_DELAY, m_window, &BarWindow::saveScreenshot);
}

void BarContext::reload()
{
    lifecycle::restart(u"Reloading Application from the bar menu..."_s);
}

void BarContext::exit()
{
    lifecycle::exit(u"Exiting Application from the bar menu..."_s);
}
