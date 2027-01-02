#include "services/bluetooth/bluetooth_monitor.h"

using namespace std::chrono_literals;

BluetoothMonitor::BluetoothMonitor(QObject *parent)
    : BluetoothMonitor(BluetoothService::shared(), parent)
{
}

BluetoothMonitor::BluetoothMonitor(std::shared_ptr<BluetoothService> service, QObject *parent)
    : QObject(parent)
    , m_service(std::move(service))
{
    m_errorShown.setSingleShot(true);
    m_errorShown.setInterval(4s);
    connect(&m_errorShown, &QTimer::timeout, this, [this] { setError({}); });

    connect(m_service.get(), &BluetoothService::statusChanged, this, &BluetoothMonitor::onStatus);
    connect(m_service.get(), &BluetoothService::scanned, this, &BluetoothMonitor::onScanned);
    connect(m_service.get(), &BluetoothService::failed, this, [this](const QString &error) {
        if (m_watching) {
            setBusy(false);
            showError(error);
        }
    });
    connect(m_service.get(), &BluetoothService::connectionFinished, this, [this](const QString &error) {
        m_pending.clear();
        emit stateChanged();
        if (!error.isEmpty() && m_watching)
            showError(error);
    });
    onStatus(m_service->status());
}

void BluetoothMonitor::setWatching(bool watching)
{
    if (watching == m_watching)
        return;
    m_watching = watching;
    emit settingsChanged();
    if (watching) {
        m_devices.update(m_service->status().devices);
        showNearby();
        refresh();
    } else {
        m_pending.clear();
        m_busy = false;
        emit stateChanged();
    }
}

void BluetoothMonitor::refresh()
{
    m_scanning = false;
    setError({});
    setBusy(true);
    m_service->refresh();
}

void BluetoothMonitor::scan()
{
    m_scanning = true;
    setError({});
    setBusy(true);
    m_service->scan();
}

void BluetoothMonitor::setRadio(bool on)
{
    if (!m_service->turn(on)) {
        showError(u"Unable to change Bluetooth power"_s);
        return;
    }
    setBusy(true);
    setRadioOn(on, on ? m_connected : QVariantList());
}

void BluetoothMonitor::connectDevice(const QString &address)
{
    setConnected(address, true);
}

void BluetoothMonitor::disconnectDevice(const QString &address)
{
    setConnected(address, false);
}

void BluetoothMonitor::setConnected(const QString &address, bool connected)
{
    // One at a time
    if (!m_pending.isEmpty())
        return;
    m_pending = address;
    emit stateChanged();
    m_service->setConnected(address, connected);
}

void BluetoothMonitor::setRadioOn(bool on, const QVariantList &connected)
{
    if (on != m_radioOn || connected != m_connected) {
        m_radioOn = on;
        m_connected = connected;
        emit statusChanged();
    }
}

void BluetoothMonitor::setBusy(bool busy)
{
    if (busy != m_busy) {
        m_busy = busy;
        emit stateChanged();
    }
}

void BluetoothMonitor::setError(const QString &error)
{
    if (error != m_error) {
        m_error = error;
        emit stateChanged();
    }
}

void BluetoothMonitor::showError(const QString &error)
{
    setError(error);
    m_errorShown.start();
}

// Updates the nearby devices without the ones that have been paired in the meantime
void BluetoothMonitor::showNearby()
{
    QList<BluetoothDevice> nearby = m_nearby.rows();
    nearby.removeIf([this](const BluetoothDevice &device) { return m_devices.contains(device.address); });
    m_nearby.update(nearby);
}

void BluetoothMonitor::onStatus(const BluetoothStatus &status)
{
    QVariantList connected;
    for (const BluetoothDevice &device : status.devices) {
        if (device.connected)
            connected.append(device.name);
    }
    setRadioOn(status.on, connected);
    if (!m_watching)
        return;
    m_devices.update(status.devices);
    if (!status.on) {
        m_nearby.update({});
        setBusy(false);
    } else if (!m_scanning) {
        showNearby();
        setBusy(false);
    }
}

void BluetoothMonitor::onScanned(const QList<BluetoothDevice> &devices)
{
    if (!m_watching)
        return;
    setBusy(false);
    QList<BluetoothDevice> known = devices, others = devices;
    known.removeIf([](const BluetoothDevice &device) { return !device.known; });
    others.removeIf([](const BluetoothDevice &device) { return device.known; });
    m_devices.update(known);
    if (std::exchange(m_scanning, false))
        m_nearby.update(others);
    else
        showNearby();
}
