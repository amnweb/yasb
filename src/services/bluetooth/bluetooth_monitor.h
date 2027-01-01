#pragma once

#include "services/bluetooth/bluetooth_service.h"
#include "services/bluetooth/device_list.h"

#include <QTimer>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

// The state of Bluetooth and the connected devices. While watching is set, it also provides the lists of devices.
class BluetoothMonitor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool radioOn READ radioOn NOTIFY statusChanged)
    // The names of all connected devices
    Q_PROPERTY(QVariantList connected READ connected NOTIFY statusChanged)
    // All paired and known devices
    Q_PROPERTY(RowModel *devices READ devices CONSTANT)
    // All other devices found by the last scan
    Q_PROPERTY(RowModel *nearby READ nearby CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    // The address of the device that is being connected or disconnected. Empty if there is none.
    Q_PROPERTY(QString pending READ pending NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    // Set while a popup shows the devices
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY settingsChanged)

public:
    explicit BluetoothMonitor(QObject *parent = nullptr);
    explicit BluetoothMonitor(std::shared_ptr<BluetoothService> service, QObject *parent = nullptr);

    bool radioOn() const { return m_radioOn; }
    QVariantList connected() const { return m_connected; }
    DeviceList *devices() { return &m_devices; }
    DeviceList *nearby() { return &m_nearby; }
    bool busy() const { return m_busy; }
    QString pending() const { return m_pending; }
    QString error() const { return m_error; }
    bool watching() const { return m_watching; }
    void setWatching(bool watching);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void scan();
    Q_INVOKABLE void setRadio(bool on);
    Q_INVOKABLE void connectDevice(const QString &address);
    Q_INVOKABLE void disconnectDevice(const QString &address);

Q_SIGNALS:
    void statusChanged();
    void stateChanged();
    void settingsChanged();

private:
    void setRadioOn(bool on, const QVariantList &connected);
    void setBusy(bool busy);
    void setError(const QString &error);
    void showError(const QString &error);
    void setConnected(const QString &address, bool connected);
    void showNearby();

    void onStatus(const BluetoothStatus &status);
    void onScanned(const QList<BluetoothDevice> &devices);

    const std::shared_ptr<BluetoothService> m_service;
    bool m_radioOn = false;
    QVariantList m_connected;
    DeviceList m_devices;
    DeviceList m_nearby;
    bool m_busy = false;
    // The results of the last scan are kept until the new one has finished
    bool m_scanning = false;
    QString m_pending;
    QString m_error;
    QTimer m_errorShown;
    bool m_watching = false;
};
