#include "services/bluetooth/bluetooth_monitor.h"
#include "support/testing.h"

namespace {

BluetoothDevice device(const QString &name, quint64 number, bool known, bool connected = false)
{
    BluetoothDevice device;
    device.name = name;
    device.number = number;
    device.address = bluetoothAddress(number);
    device.known = known;
    device.setConnected(connected);
    return device;
}

BluetoothDevice headphones(bool connected = true)
{
    BluetoothDevice headphones = device(u"WH-1000XM4"_s, 1, true);
    headphones.setClass(4, 6);
    headphones.setConnected(connected);
    if (connected)
        headphones.battery = 80;
    return headphones;
}

const BluetoothDevice MOUSE = device(u"MX Master"_s, 2, true);
const BluetoothDevice KEYBOARD = device(u"keys"_s, 3, true, true);
const BluetoothDevice PHONE = device(u"Pixel"_s, 4, false);

// Stands in for Windows
class FakeBluetooth : public BluetoothService
{
public:
    void refresh() override { calls.append(u"refresh"_s); }
    void scan() override { calls.append(u"scan"_s); }
    bool turn(bool on) override
    {
        calls.append(u"turn %1"_s.arg(on));
        return allowsTurning;
    }
    void setConnected(const QString &address, bool connected) override
    {
        calls.append(u"%1 %2"_s.arg(connected ? u"connect"_s : u"disconnect"_s, address));
    }
    void tell(bool on, const QList<BluetoothDevice> &devices = {}) { setStatus({on, devices}); }

    QStringList calls;
    bool allowsTurning = true;
};

QStringList names(const DeviceList *devices)
{
    QStringList names;
    for (const BluetoothDevice &device : devices->rows())
        names.append(device.name);
    return names;
}

} // namespace

class TestBluetooth : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_windows = std::make_shared<FakeBluetooth>();
        m_monitor = std::make_unique<BluetoothMonitor>(m_windows);
    }

    void aClassOfDeviceTellsTheKind_data()
    {
        QTest::addColumn<int>("major");
        QTest::addColumn<int>("minor");
        QTest::addColumn<QString>("kind");
        QTest::newRow("tablet") << 1 << 7 << u"tablet"_s;
        QTest::newRow("laptop") << 1 << 3 << u"laptop"_s;
        QTest::newRow("desktop") << 1 << 1 << u"computer"_s;
        QTest::newRow("phone") << 2 << 3 << u"phone"_s;
        QTest::newRow("hands-free") << 4 << 2 << u"headset"_s;
        QTest::newRow("headphones") << 4 << 6 << u"headphones"_s;
        QTest::newRow("loudspeaker") << 4 << 5 << u"speaker"_s;
        QTest::newRow("keyboard") << 5 << 0x10 << u"keyboard"_s;
        QTest::newRow("mouse") << 5 << 0x20 << u"mouse"_s;
        QTest::newRow("gamepad") << 5 << 2 << u"controller"_s;
        QTest::newRow("camera") << 6 << 8 << u"camera"_s;
        QTest::newRow("printer") << 6 << 0x20 << u"generic"_s;
        QTest::newRow("watch") << 7 << 1 << u"watch"_s;
        QTest::newRow("unknown") << 31 << 0 << u"generic"_s;
    }
    void aClassOfDeviceTellsTheKind()
    {
        QFETCH(int, major);
        QFETCH(int, minor);
        BluetoothDevice device;
        device.setClass(major, minor);
        QTEST(device.kind, "kind");
    }

    void anAppearanceTellsTheKind()
    {
        const auto kindOf = [](int category, int subcategory) {
            BluetoothDevice device;
            device.setAppearance(category, subcategory);
            device.setConnected(true);
            return QString(device.kind + u' ' + device.profiles.join(u','));
        };
        QCOMPARE(kindOf(15, 1), u"keyboard input"_s);
        QCOMPARE(kindOf(15, 2), u"mouse input"_s);
        QCOMPARE(kindOf(15, 4), u"controller input"_s);
        QCOMPARE(kindOf(15, 8), u"generic "_s);
        QCOMPARE(kindOf(1, 0), u"phone "_s);
        QCOMPARE(kindOf(3, 0), u"watch "_s);
    }

    void aRowHasABatteryAndProfilesOnlyWhileConnected()
    {
        BluetoothDevice device = headphones();
        QCOMPARE(device.address, u"00:00:00:00:00:01"_s);
        QVERIFY(device.canConnect() && !MOUSE.canConnect());
        QCOMPARE(device.profiles, QStringList({u"mic"_s, u"audio"_s}));
        device.setConnected(false);
        QCOMPARE(device.battery, -1);
        QCOMPARE(device.profiles, QStringList());
        // Windows has no function to connect Bluetooth LE audio devices
        device.isLe = true;
        QVERIFY(!device.canConnect());
        QCOMPARE(bluetoothAddress(0xA1B2C3D4E5F6), u"A1:B2:C3:D4:E5:F6"_s);
    }

    void theBarGetsTheConnectedDevices()
    {
        QSignalSpy changed(m_monitor.get(), &BluetoothMonitor::statusChanged);
        m_windows->tell(true, {headphones(), MOUSE, KEYBOARD});
        QVERIFY(m_monitor->radioOn());
        QCOMPARE(m_monitor->connected(), QVariantList({u"WH-1000XM4"_s, u"keys"_s}));
        m_windows->tell(true, {headphones(), KEYBOARD});
        QCOMPARE(changed.size(), 1);
        // The lists are only loaded while a popup is open
        QCOMPARE(m_monitor->devices()->count(), 0);

        // A monitor that is created later, for example after the bars were reloaded
        const BluetoothMonitor later(m_windows);
        QCOMPARE(later.connected(), QVariantList({u"WH-1000XM4"_s, u"keys"_s}));
    }

    void watchingListsTheKnownDevices()
    {
        m_windows->tell(true, {MOUSE, headphones(), KEYBOARD});
        m_monitor->setWatching(true);
        QCOMPARE(m_windows->calls, QStringList(u"refresh"_s));
        QVERIFY(m_monitor->busy());
        QCOMPARE(names(m_monitor->devices()), QStringList({u"keys"_s, u"WH-1000XM4"_s, u"MX Master"_s}));
        m_windows->tell(true, {MOUSE, headphones()});
        QVERIFY(!m_monitor->busy());
        QCOMPARE(names(m_monitor->devices()), QStringList({u"WH-1000XM4"_s, u"MX Master"_s}));
    }

    void aScanListsNewDevicesApartFromKnownOnes()
    {
        m_monitor->setWatching(true);
        m_monitor->scan();
        QCOMPARE(m_windows->calls.last(), u"scan"_s);
        // Known devices are listed first, and the scan continues
        m_windows->tell(true, {headphones(), MOUSE});
        QVERIFY(m_monitor->busy());
        emit m_windows->scanned({headphones(), MOUSE, PHONE});
        QVERIFY(!m_monitor->busy());
        QCOMPARE(names(m_monitor->devices()), QStringList({u"WH-1000XM4"_s, u"MX Master"_s}));
        QCOMPARE(names(m_monitor->nearby()), QStringList(u"Pixel"_s));

        // The device stays in the list until it is paired
        m_monitor->refresh();
        m_windows->tell(true, {headphones(), MOUSE});
        QCOMPARE(names(m_monitor->nearby()), QStringList(u"Pixel"_s));
        m_windows->tell(true, {headphones(), MOUSE, device(u"Pixel"_s, 4, true)});
        QCOMPARE(names(m_monitor->nearby()), QStringList());
        QCOMPARE(names(m_monitor->devices()), QStringList({u"WH-1000XM4"_s, u"MX Master"_s, u"Pixel"_s}));
    }

    void turningItOffEmptiesTheLists()
    {
        m_monitor->setWatching(true);
        m_monitor->scan();
        m_windows->tell(true, {headphones()});
        emit m_windows->scanned({headphones(), PHONE});
        m_monitor->setRadio(false);
        QCOMPARE(m_windows->calls.last(), u"turn 0"_s);
        QVERIFY(!m_monitor->radioOn());
        QCOMPARE(m_monitor->connected(), QVariantList());
        QVERIFY(m_monitor->busy());
        m_windows->tell(false);
        QCOMPARE(m_monitor->devices()->count() + m_monitor->nearby()->count(), 0);
        QVERIFY(!m_monitor->busy());
    }

    void errorsAreShown()
    {
        m_windows->tell(true, {headphones()});
        m_windows->allowsTurning = false;
        m_monitor->setRadio(false);
        QVERIFY(m_monitor->radioOn());
        QCOMPARE(m_monitor->error(), u"Unable to change Bluetooth power"_s);

        m_monitor->setWatching(true);
        QCOMPARE(m_monitor->error(), QString());
        emit m_windows->failed(u"Failed to scan for devices"_s);
        QVERIFY(!m_monitor->busy());
        QCOMPARE(m_monitor->error(), u"Failed to scan for devices"_s);
        m_monitor->setWatching(false);
        m_monitor->refresh();
        // The error is ignored, because no popup is open
        emit m_windows->failed(u"Bluetooth refresh failed"_s);
        QCOMPARE(m_monitor->error(), QString());
    }

    void oneDeviceConnectsAtATime()
    {
        m_monitor->setWatching(true);
        m_monitor->connectDevice(MOUSE.address);
        m_monitor->disconnectDevice(headphones().address);
        QCOMPARE(m_windows->calls.last(), u"connect 00:00:00:00:00:02"_s);
        QCOMPARE(m_monitor->pending(), MOUSE.address);
        emit m_windows->connectionFinished(u"Failed to connect device"_s);
        QCOMPARE(m_monitor->pending(), QString());
        QCOMPARE(m_monitor->error(), u"Failed to connect device"_s);
        m_monitor->disconnectDevice(headphones().address);
        QCOMPARE(m_windows->calls.last(), u"disconnect 00:00:00:00:00:01"_s);
        emit m_windows->connectionFinished({});
        QCOMPARE(m_monitor->pending(), QString());
    }

    // Reads the real Bluetooth status of this PC
    void windowsTellsItsStatus()
    {
        std::shared_ptr<BluetoothService> service = BluetoothService::shared();
        QCOMPARE(BluetoothService::shared(), service);
        QSignalSpy told(service.get(), &BluetoothService::statusChanged);
        QTRY_VERIFY(!told.isEmpty());
        for (const BluetoothDevice &device : service->status().devices)
            QVERIFY(device.known && !device.name.isEmpty());
        QSignalSpy gone(service.get(), &QObject::destroyed);
        const QPointer<BluetoothService> watched = service.get();
        service.reset();
        QTRY_VERIFY(watched.isNull());
        QCOMPARE(gone.size(), 1);
    }

private:
    std::shared_ptr<FakeBluetooth> m_windows;
    std::unique_ptr<BluetoothMonitor> m_monitor;
};

YASB_TEST(TestBluetooth)
#include "tst_bluetooth.moc"
