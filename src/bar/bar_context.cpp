#include "bar/bar_context.h"

#include "app/lifecycle.h"
#include "bar/bar_window.h"

BarContext::BarContext(BarWindow *window)
    : m_window(window)
{
}

void BarContext::setTheme(QObject *theme)
{
    m_theme = theme;
    emit themeChanged();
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
    return config::edgeName(m_window->config().edge);
}

bool BarContext::autoHide() const
{
    return m_window->autoHide() != nullptr;
}

void BarContext::setAutoHide(bool enabled)
{
    m_window->setAutoHide(enabled);
}

void BarContext::reload()
{
    lifecycle::restart(u"Reloading Application from the bar menu..."_s);
}

void BarContext::exit()
{
    lifecycle::exit(u"Exiting Application from the bar menu..."_s);
}
