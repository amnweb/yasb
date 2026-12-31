#include "services/logitech/hid_collection.h"
#include "services/logitech/logitech_monitor.h"
#include "support/testing.h"

#include <QElapsedTimer>

#include <functional>

using namespace hidpp;

namespace {

QByteArray bytes(std::initializer_list<int> values, int length = 0)
{
    QByteArray bytes;
    for (const int value : values)
        bytes.append(char(value));
    return bytes.leftJustified(length, '\0');
}

struct FakeDevice
{
    QByteArray name;
    int type;
    // The index of every feature
    QHash<int, int> features;
    QByteArray battery;
    QByteArray unit = bytes({0, 0, 0, 0});
    QByteArray capability = {};

    QByteArray answer(int feature, int function, const QByteArray &parameters) const
    {
        if (feature == ROOT_INDEX)
            return bytes({features.value(byteAt(parameters, 0) << 8 | byteAt(parameters, 1))});
        if (feature == features.value(DEVICE_INFO))
            return bytes({1}) + unit + bytes({0, 6});
        if (feature == features.value(DEVICE_NAME)) {
            return function == 0   ? bytes({int(name.size())})
                   : function == 1 ? name.mid(byteAt(parameters, 0), 16)
                                   : bytes({type});
        }
        return function == capabilityFunction(quint16(features.key(feature))) ? capability : battery;
    }
};

const FakeDevice MOUSE{"MX Master 3 for Business"_ba,
                       3,
                       {{DEVICE_INFO, 2}, {DEVICE_NAME, 3}, {BATTERY_STATUS, 8}},
                       bytes({50, 20, 0}),
                       bytes({0xD0, 0xB2, 0xC0, 0xF8}),
                       bytes({4, 0x04})};
const FakeDevice OTHER_MOUSE{MOUSE.name,      3, MOUSE.features, bytes({90, 50, 0}), bytes({0x11, 0x22, 0x33, 0x44}),
                             MOUSE.capability};
const FakeDevice KEYBOARD{"MX Keys S"_ba,
                          0,
                          {{DEVICE_INFO, 2}, {DEVICE_NAME, 3}, {UNIFIED_BATTERY, 6}},
                          bytes({81, 4, 0, 0}),
                          bytes({0, 0, 0, 0}),
                          bytes({0x0F, 0x02})};
const FakeDevice WITHOUT_BATTERY{"Wired Keyboard"_ba, 0, {{DEVICE_INFO, 2}, {DEVICE_NAME, 3}}, {}};

const QString RECEIVER_PATH = u"receiver-path"_s;
const QString BLUETOOTH_PATH = u"bluetooth-path"_s;

// A fake receiver with devices, by their index
class FakeLink : public HidppLink
{
public:
    std::optional<QByteArray> ask(const QString &, quint8 index, quint8 feature, quint8 function,
                                  const QByteArray &parameters) override
    {
        const auto device = devices.constFind(index);
        return device != devices.cend() ? std::optional(device->answer(feature, function, parameters)) : std::nullopt;
    }
    std::optional<QByteArray> askRegister(const QString &endpoint, quint8 action, quint8 address,
                                          const QByteArray &parameters) override
    {
        const QByteArray asked = bytes({action, address}) + parameters;
        registers.append(asked.toHex(' '));
        if (address == REGISTER_NOTIFICATIONS)
            return action == GET_REGISTER ? notifications : bytes({0, 0, 0});
        if (!announces)
            return std::nullopt;
        for (const int index : devices.keys())
            all->onReport(endpoint, bytes({SHORT_REPORT, index, 0x41, 0x04, 0x22, 0, 0}));
        return bytes({0, 0, 0});
    }

    LogitechDevices *all = nullptr;
    QMap<int, FakeDevice> devices;
    QByteArrayList registers;
    QByteArray notifications = bytes({0, 0, 0});
    bool announces = true;
};

QByteArray linkChange(int index, bool connected)
{
    return bytes({SHORT_REPORT, index, 0x41, 0x04, connected ? 0x22 : 0x62, 0, 0});
}

class FakeService : public LogitechService
{
public:
    void refresh() override { ++refreshes; }
    void tell(const QList<LogitechDevice> &devices) { setDevices(devices); }

    int refreshes = 0;
};

LogitechDevice row(const QString &name, int percent)
{
    return {.id = name, .name = name, .battery = {.percent = percent}};
}

} // namespace

class TestLogitech : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_told.clear();
        m_link = FakeLink();
        m_devices = std::make_unique<LogitechDevices>(
            m_link, [this](const QList<LogitechDevice> &devices) { m_told.append(devices); });
        m_link.all = m_devices.get();
    }

    void aBatteryIsReadFromEachFeature_data()
    {
        QTest::addColumn<int>("feature");
        QTest::addColumn<QByteArray>("answer");
        QTest::addColumn<bool>("exact");
        QTest::addColumn<Battery>("battery");
        const auto add = [](const char *name, int feature, const QByteArray &answer, bool exact,
                            const Battery &battery) { QTest::newRow(name) << feature << answer << exact << battery; };
        add("unified", UNIFIED_BATTERY, bytes({72, 4, 1, 1}), true, {72, u"good"_s, true, false, -1, u"percent"_s});
        add("unified, a level", UNIFIED_BATTERY, bytes({0, 2, 0, 0}), true, {.level = u"low"_s, .source = u"level"_s});
        add("unified, full", UNIFIED_BATTERY, bytes({100, 8, 3, 1}), true,
            {100, u"full"_s, false, true, -1, u"percent"_s});
        add("unified, not exact", UNIFIED_BATTERY, bytes({72, 4, 0, 0}), false,
            {.level = u"good"_s, .source = u"level"_s});
        add("status, steps", BATTERY_STATUS, bytes({50, 20, 0}), false, {50, u"good"_s, false, false, -1, u"steps"_s});
        add("status, exact", BATTERY_STATUS, bytes({45, 44, 1}), true, {45, u"low"_s, true, false, -1, u"percent"_s});
        add("status, charging", BATTERY_STATUS, bytes({0, 0, 1}), false, {.charging = true, .source = u"steps"_s});
        add("status, full", BATTERY_STATUS, bytes({0, 0, 3}), false, {100, u"full"_s, false, true, -1, u"steps"_s});
        add("voltage", BATTERY_VOLTAGE, bytes({0x0F, 0x6E, 0}), true,
            {74, u"good"_s, false, false, 3950, u"voltage"_s});
        add("voltage, full", BATTERY_VOLTAGE, bytes({0x10, 0x5A, 0x81}), true,
            {100, u"full"_s, false, true, 4186, u"voltage"_s});
        add("voltage, charging", BATTERY_VOLTAGE, bytes({0x0F, 0x6E, 0x80}), true,
            {74, u"good"_s, true, false, 3950, u"voltage"_s});
        add("voltage, a fault", BATTERY_VOLTAGE, bytes({0x0F, 0x6E, 0x82}), true,
            {74, u"good"_s, false, false, 3950, u"voltage"_s});
        add("voltage, critical", BATTERY_VOLTAGE, bytes({0x0F, 0x6E, 0x20}), true,
            {74, u"critical"_s, false, false, 3950, u"voltage"_s});
    }
    void aBatteryIsReadFromEachFeature()
    {
        QFETCH(int, feature);
        QFETCH(QByteArray, answer);
        QFETCH(bool, exact);
        QFETCH(Battery, battery);
        const auto read = hidpp::battery(quint16(feature), answer, exact);
        QVERIFY(read.has_value());
        QCOMPARE(read->percent, battery.percent);
        QCOMPARE(read->level, battery.level);
        QCOMPARE(read->source, battery.source);
        QCOMPARE(read->voltage, battery.voltage);
        QVERIFY(*read == battery);
        QVERIFY(!hidpp::battery(quint16(feature), answer.first(2), exact));
    }

    void levelsAndVoltages()
    {
        QStringList levels;
        for (const int value : {5, 10, 11, 29, 30, 80, 81, 100})
            levels.append(levelOfSteps(value));
        QCOMPARE(levels.join(u' '), u"critical critical low low good good full full"_s);
        QCOMPARE(percentOfVoltage(4300), 100);
        QCOMPARE(percentOfVoltage(3400), 0);
        QCOMPARE(percentOfVoltage(3811), 50);
        for (int millivolts = 3450; millivolts < 4250; ++millivolts)
            QVERIFY(percentOfVoltage(millivolts) <= percentOfVoltage(millivolts + 1));

        QVERIFY(measuresPercent(UNIFIED_BATTERY, bytes({0x0F, 0x02})));
        QVERIFY(!measuresPercent(UNIFIED_BATTERY, bytes({0x0F, 0x00})));
        QVERIFY(measuresPercent(BATTERY_STATUS, bytes({100, 0x02})));
        QVERIFY(!measuresPercent(BATTERY_STATUS, bytes({4, 0x04})));
        QVERIFY(!measuresPercent(BATTERY_STATUS, bytes({4, 0x02})));
    }

    void anAnswerBelongsToItsQuestion()
    {
        const Request request{2, 7, 0, 5};
        QCOMPARE(request.report(bytes({50, 20})), bytes({0x11, 2, 7, 0x05, 50, 20}, LONG_LENGTH));
        QVERIFY(request.isAnsweredBy(request.report({})));
        QVERIFY(!(Request{2, 7, 0, 6}).isAnsweredBy(request.report({})));
        QVERIFY(!(Request{1, 7, 0, 5}).isAnsweredBy(request.report({})));

        // Rejected by the device, or by the receiver if there is no device
        QVERIFY((Request{1, 0, 0, 3}).isRefusedBy(bytes({0x11, 1, 0xFF, 0, 0x03, 5}, LONG_LENGTH)));
        const QByteArray empty = bytes({0x10, 3, 0x8F, 0, 0x1A, 9, 0});
        QVERIFY((Request{3, 0, 1, 0xA}).isRefusedBy(empty));
        QVERIFY(!(Request{3, 0, 1, 0xB}).isRefusedBy(empty));

        const RegisterRequest flags{SET_REGISTER, REGISTER_NOTIFICATIONS};
        QCOMPARE(flags.report(bytes({0, 1, 0})), bytes({0x10, 0xFF, 0x80, 0, 0, 1, 0}));
        QVERIFY(flags.isAnsweredBy(bytes({0x10, 0xFF, 0x80, 0, 0, 0, 0})));
        QVERIFY(flags.isRefusedBy(bytes({0x10, 0xFF, 0x8F, 0x80, 0, 1, 0})));
    }

    void whatDevicesTellByThemselves()
    {
        QCOMPARE(connectionChange(bytes({0x10, 1, 0x41, 4, 0x22, 0x82, 0x40})), (ConnectionChange{1, true}));
        QCOMPARE(connectionChange(bytes({0x10, 2, 0x41, 4, 0x61, 0x8A, 0x40})), (ConnectionChange{2, false}));
        QCOMPARE(connectionChange(bytes({0x11, 1, 0x41, 0x10, 1}, LONG_LENGTH)), (ConnectionChange{1, true}));
        QVERIFY(!connectionChange(bytes({0x10, 0xFF, 0x41, 0, 0, 0, 0})));
        QCOMPARE(hidpp::event(bytes({0x11, 1, 8, 0, 50}, LONG_LENGTH)), (Event{1, 8, 0}));
        // A response for another program
        QVERIFY(!hidpp::event(bytes({0x11, 1, 8, 5, 50}, LONG_LENGTH)));
    }

    void thePartsOfOneReceiverBelongTogether()
    {
        const QString shortPath = u"\\\\?\\HID#VID_046D&PID_C52B&MI_02&Col01#7&279f316b&0&0000#{4d1e}"_s;
        const QString longPath = u"\\\\?\\HID#VID_046D&PID_C52B&MI_02&Col02#7&279f316b&0&0001#{4d1e}"_s;
        const QString other = u"\\\\?\\HID#VID_046D&PID_C548&MI_02&Col02#7&1111aaaa&0&0001#{4d1e}"_s;
        QCOMPARE(HidCollectionInfo{shortPath}.endpoint(), HidCollectionInfo{longPath}.endpoint());
        QVERIFY(HidCollectionInfo{shortPath}.endpoint() != HidCollectionInfo{other}.endpoint());
    }

    void aReceiverListsItsDevices()
    {
        openReceiver({{1, MOUSE}, {2, KEYBOARD}});
        QCOMPARE(m_told.last().size(), 2);
        const LogitechDevice keyboard = m_told.last()[0], mouse = m_told.last()[1];
        QCOMPARE(mouse.name, u"MX Master 3 for Business"_s);
        QCOMPARE(mouse.kind, u"mouse"_s);
        QCOMPARE(mouse.connection, u"receiver"_s);
        QVERIFY(mouse.online);
        QVERIFY(mouse.battery == (Battery{50, u"good"_s, false, false, -1, u"steps"_s}));
        QCOMPARE(keyboard.kind, u"keyboard"_s);
        QVERIFY(keyboard.battery == (Battery{81, u"good"_s, false, false, -1, u"percent"_s}));
        QVERIFY(keyboard.id != mouse.id);
    }

    void aReceiverIsToldToNotifyOnlyWhenItDoesNot()
    {
        openReceiver({});
        QVERIFY(m_link.registers.contains("80 00 00 01 00"_ba));
        m_link.registers.clear();
        m_link.notifications = bytes({0x10, 0x01, 0});
        openReceiver({});
        QCOMPARE(m_link.registers, QByteArrayList({"81 00"_ba, "80 02 02"_ba}));
    }

    void withoutAnnouncementsEveryPlaceIsTried()
    {
        m_link.announces = false;
        openReceiver({{4, MOUSE}});
        QCOMPARE(shown(), QStringList(u"MX Master 3 for Business receiver online"_s));
    }

    void aDeviceTellsItsBattery()
    {
        openReceiver({{1, MOUSE}, {2, KEYBOARD}});
        const qsizetype told = m_told.size();
        report(bytes({0x11, 1, 8, 0, 20, 5, 0}, LONG_LENGTH));
        QCOMPARE(m_told.size(), told + 1);
        QCOMPARE(m_told.last()[1].battery.percent, 20);
        // Another feature
        report(bytes({0x11, 1, 5, 0, 1, 2, 3}, LONG_LENGTH));
        QCOMPARE(m_told.size(), told + 1);
    }

    void aDeviceThatDropsOffKeepsItsLastCharge()
    {
        openReceiver({{1, MOUSE}});
        report(linkChange(1, false));
        QCOMPARE(m_told.last()[0].battery.percent, 50);
        QVERIFY(!m_told.last()[0].online);
        m_link.devices[1].battery = bytes({20, 5, 0});
        report(linkChange(1, true));
        doTasks();
        QCOMPARE(m_told.last()[0].battery.percent, 20);
        QVERIFY(m_told.last()[0].online);
    }

    void aDeviceThatSleptIsReadWhenItWakes()
    {
        openReceiver({});
        QCOMPARE(m_told.size(), 0);
        m_link.devices[2] = KEYBOARD;
        report(bytes({0x11, 2, 6, 0, 80, 4, 0, 0}, LONG_LENGTH));
        doTasks();
        QCOMPARE(shown(), QStringList(u"MX Keys S receiver online"_s));
    }

    void aDeviceWithoutABatteryIsNotAskedAgain()
    {
        openReceiver({{1, WITHOUT_BATTERY}});
        QCOMPARE(m_told.size(), 0);
        report(bytes({0x11, 1, 4, 0, 1, 2, 3}, LONG_LENGTH));
        QVERIFY(!m_devices->hasTasks());
    }

    void aRefreshReadsTheOnlineDevices()
    {
        openReceiver({{1, MOUSE}, {2, KEYBOARD}});
        report(linkChange(2, false));
        m_link.devices[1].battery = bytes({30, 20, 0});
        m_link.devices[2].battery = bytes({10, 1, 0, 0});
        m_devices->refresh();
        QVERIFY(m_devices->readsBatteries());
        m_devices->doTask();
        QVERIFY(!m_devices->readsBatteries() && !m_devices->hasTasks());
        QCOMPARE(m_told.last()[0].battery.percent, 30);
        QCOMPARE(m_told.last()[1].battery.percent, 81);
    }

    void anUnpluggedReceiverLeavesItsDevicesOffline()
    {
        openReceiver({{1, MOUSE}});
        m_devices->refresh();
        m_devices->close(RECEIVER_PATH);
        QVERIFY(!m_devices->hasTasks());
        QCOMPARE(shown(), QStringList(u"MX Master 3 for Business receiver offline"_s));
        // Connected to a different port
        m_devices->open(u"other-port"_s, false);
        doTasks();
        QCOMPARE(shown(), QStringList(u"MX Master 3 for Business receiver online"_s));
    }

    void aDeviceThatChangesItsConnectionIsListedOnce()
    {
        openReceiver({{RECEIVER, MOUSE}});
        QCOMPARE(shown(), QStringList(u"MX Master 3 for Business usb online"_s));
        m_devices->close(RECEIVER_PATH);

        m_devices->open(BLUETOOTH_PATH, true);
        doTasks();
        QCOMPARE(shown(), QStringList(u"MX Master 3 for Business bluetooth online"_s));
        // The receiver reports the mouse before its Bluetooth connection has ended
        m_link.devices = {{1, MOUSE}};
        m_devices->open(RECEIVER_PATH, false);
        doTasks();
        m_devices->close(BLUETOOTH_PATH);
        QCOMPARE(shown(), QStringList(u"MX Master 3 for Business receiver online"_s));
    }

    void equalDevicesAreToldApart()
    {
        openReceiver({{1, MOUSE}, {2, OTHER_MOUSE}});
        report(linkChange(2, false));
        report(linkChange(1, true));
        doTasks();
        QCOMPARE(m_told.last().size(), 2);
        QCOMPARE(m_told.last()[0].battery.percent, 50);
        QCOMPARE(m_told.last()[1].battery.percent, 90);
        QVERIFY(m_told.last()[0].online && !m_told.last()[1].online);
    }

    // Uses a pipe instead of a device
    void aCollectionReadsAndWritesUntilTheDeviceIsGone()
    {
        const QString path = u"\\\\.\\pipe\\yasb-logitech-test-%1"_s.arg(QCoreApplication::applicationPid());
        QCOMPARE(HidCollection::open({path}), nullptr);
        win::Handle device(CreateNamedPipeW(win::wide(path), PIPE_ACCESS_DUPLEX,
                                            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE, 1, 64, 64, 0, nullptr));
        const auto collection = HidCollection::open({path, false, LONG_LENGTH, SHORT_LENGTH});
        QVERIFY(collection != nullptr);

        DWORD size = 0;
        for (const QByteArray &report : {bytes({0x10, 1, 2, 3, 4, 5, 6}), bytes({0x11}, LONG_LENGTH)}) {
            QCOMPARE(collection->take(), QByteArray());
            QVERIFY(WriteFile(device.get(), report.constData(), DWORD(report.size()), &size, nullptr));
            QCOMPARE(WaitForSingleObject(collection->ready(), 1000), DWORD(WAIT_OBJECT_0));
            QCOMPARE(collection->take(), report);
        }
        QVERIFY(collection->write(bytes({0x10, 9})));
        QByteArray received(64, '\0');
        QVERIFY(ReadFile(device.get(), received.data(), 64, &size, nullptr));
        QCOMPARE(received.first(size), bytes({0x10, 9}, SHORT_LENGTH));

        device.reset();
        QCOMPARE(WaitForSingleObject(collection->ready(), 1000), DWORD(WAIT_OBJECT_0));
        QVERIFY(!collection->take());
        QVERIFY(!collection->write(bytes({0x10})));
        // The destructor must not wait for a read that was never started
    }

    void theMonitorFollowsTheService()
    {
        const auto service = std::make_shared<FakeService>();
        service->tell({row(u"mouse"_s, 50), row(u"keys"_s, 80)});
        LogitechMonitor monitor(service);
        QCOMPARE(monitor.devices()->count(), 2);

        QSignalSpy changed(monitor.devices(), &QAbstractItemModel::dataChanged);
        QSignalSpy inserted(monitor.devices(), &QAbstractItemModel::rowsInserted);
        service->tell({row(u"mouse"_s, 20), row(u"keys"_s, 80)});
        QCOMPARE(changed.size(), 1);
        QCOMPARE(inserted.size(), 0);
        const int percent = monitor.devices()->roleNames().key("percent"_ba);
        QCOMPARE(monitor.devices()->data(monitor.devices()->index(0), percent), QVariant(20));
    }

    void itLoadsUntilTheDevicesHaveAnswered()
    {
        const auto service = std::make_shared<FakeService>();
        LogitechMonitor monitor(service), other(service);
        QElapsedTimer time;
        time.start();
        monitor.refresh();
        monitor.refresh();
        QCOMPARE(service->refreshes, 1);
        QVERIFY(monitor.loading() && !other.loading());
        emit service->refreshed();
        // Long enough to notice it
        QVERIFY(monitor.loading());
        QTRY_VERIFY(!monitor.loading());
        QVERIFY(time.elapsed() >= 550);
        QVERIFY(!other.loading());
    }

    // Reads the real devices of this PC
    void theServiceAnswersAndStops()
    {
        std::shared_ptr<LogitechService> service = LogitechService::shared();
        QCOMPARE(LogitechService::shared(), service);
        QSignalSpy refreshed(service.get(), &LogitechService::refreshed);
        service->refresh();
        QTRY_COMPARE_WITH_TIMEOUT(refreshed.size(), 1, 20'000);
        for (const LogitechDevice &device : service->devices())
            QVERIFY(!device.name.isEmpty());
        const QPointer<LogitechService> watched = service.get();
        service.reset();
        QTRY_VERIFY(watched.isNull());
    }

private:
    void doTasks()
    {
        while (m_devices->hasTasks())
            m_devices->doTask();
    }
    void openReceiver(const QMap<int, FakeDevice> &devices)
    {
        m_link.devices = devices;
        m_devices->open(RECEIVER_PATH, false);
        doTasks();
    }
    void report(const QByteArray &report) { m_devices->onReport(RECEIVER_PATH, report); }
    QStringList shown() const
    {
        QStringList shown;
        for (const LogitechDevice &device : m_told.last())
            shown.append(u"%1 %2 %3"_s.arg(device.name, device.connection, device.online ? u"online"_s : u"offline"_s));
        return shown;
    }

    QList<QList<LogitechDevice>> m_told;
    FakeLink m_link;
    std::unique_ptr<LogitechDevices> m_devices;
};

YASB_TEST(TestLogitech)
#include "tst_logitech.moc"
