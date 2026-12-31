#include "services/logitech/logitech_monitor.h"

namespace {
// In milliseconds. The loading state is shown for at least this long, so that it doesn't flicker.
constexpr qint64 SHORTEST_LOADING = 600;
} // namespace

LogitechMonitor::LogitechMonitor(QObject *parent)
    : LogitechMonitor(LogitechService::shared(), parent)
{
}

LogitechMonitor::LogitechMonitor(std::shared_ptr<LogitechService> service, QObject *parent)
    : QObject(parent)
    , m_service(std::move(service))
{
    m_loaded.setSingleShot(true);
    connect(&m_loaded, &QTimer::timeout, this, [this] { setLoading(false); });
    connect(m_service.get(), &LogitechService::devicesChanged, &m_devices, &LogitechDeviceList::update);
    connect(m_service.get(), &LogitechService::refreshed, this, [this] {
        // This is also emitted for a refresh of another widget
        if (m_loading && !m_loaded.isActive())
            m_loaded.start(int(std::max(SHORTEST_LOADING - m_loadingSince.elapsed(), qint64(0))));
    });
    m_devices.update(m_service->devices());
}

void LogitechMonitor::refresh()
{
    if (m_loading)
        return;
    m_loadingSince.start();
    setLoading(true);
    m_service->refresh();
}

void LogitechMonitor::setLoading(bool loading)
{
    if (loading != m_loading) {
        m_loading = loading;
        emit loadingChanged();
    }
}
