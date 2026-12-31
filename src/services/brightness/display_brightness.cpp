#include "services/brightness/display_brightness.h"

#include <QGuiApplication>
#include <QScreen>

DisplayBrightness::DisplayBrightness(QObject *parent)
    : QObject(parent)
{
    // Wait until QML has set the poll interval
    QTimer::singleShot(0, this, [this] {
        BrightnessService &service = BrightnessService::instance();
        service.pollEvery(m_pollInterval);
        connect(&service, &BrightnessService::changed, this, &DisplayBrightness::update);
        update();
    });
}

void DisplayBrightness::setWindow(QObject *object)
{
    auto *window = qobject_cast<QWindow *>(object);
    if (window == m_window)
        return;
    if (m_window != nullptr)
        m_window->disconnect(this);
    m_window = window;
    if (window != nullptr)
        connect(window, &QWindow::screenChanged, this, &DisplayBrightness::findMonitor);
    emit settingsChanged();
    findMonitor();
}

void DisplayBrightness::setPollInterval(int seconds)
{
    if (seconds == m_pollInterval)
        return;
    m_pollInterval = seconds;
    emit settingsChanged();
}

void DisplayBrightness::findMonitor()
{
    const QScreen *screen = m_window != nullptr ? m_window->screen() : nullptr;
    const auto *native = screen != nullptr ? screen->nativeInterface<QNativeInterface::QWindowsScreen>() : nullptr;
    const int monitor = native != nullptr ? int(qintptr(native->handle())) : 0;
    if (monitor == m_monitor)
        return;
    m_monitor = monitor;
    emit changed();
}

void DisplayBrightness::update()
{
    // The handle of the display may have changed
    findMonitor();
    m_displays.update(BrightnessService::instance().displays());
    emit changed();
}

int DisplayBrightness::brightness() const
{
    return m_monitor != 0 ? BrightnessService::instance().brightness(m_monitor).value_or(-1) : -1;
}

void DisplayBrightness::setBrightness(int percent)
{
    if (available())
        BrightnessService::instance().setBrightness(m_monitor, percent);
}

void DisplayBrightness::setDisplayBrightness(int display, int percent)
{
    BrightnessService::instance().setBrightness(display, percent);
}

void DisplayBrightness::setDisplayContrast(int display, int percent)
{
    BrightnessService::instance().setContrast(display, percent);
}

void DisplayBrightness::refresh()
{
    BrightnessService::instance().refresh();
}

bool DisplayBrightness::isBetween(QTime now, QTime start, QTime end)
{
    if (!start.isValid() || !end.isValid())
        return false;
    return start <= end ? start <= now && now <= end : now >= start || now <= end;
}

bool DisplayBrightness::isNight(const QString &start, const QString &end)
{
    return isBetween(QTime::currentTime(), QTime::fromString(start, Qt::ISODate), QTime::fromString(end, Qt::ISODate));
}
