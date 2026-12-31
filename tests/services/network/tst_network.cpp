#include "services/network/wifi_networks.h"
#include "support/testing.h"

#include <QSet>
#include <QThread>

using Scan = win::Wlan::Scan;
using win::WifiNetwork;

namespace {

const WifiNetwork HOME{u"Home"_s, 75, true, true, u"Home"_s, true};
const WifiNetwork HIDDEN{QString(), 90, true, false, {}, false};
const WifiNetwork CAFE{u"Cafe"_s, 40, false, false, {}, false};
const WifiNetwork NEIGHBOUR{u"Neighbour"_s, 60, true, false, {}, false};

// Replaces the Wi-Fi functions of Windows. Only read its members when the worker is idle.
class FakeWifi : public WifiService
{
public:
    explicit FakeWifi(const Events &events)
        : events(events)
    {
    }

    Scan scan() override
    {
        called(u"scan"_s);
        return scanResult;
    }
    QList<WifiNetwork> networks() override
    {
        called(u"networks"_s);
        return found;
    }
    void forget(const QString &profile) override { called(u"forget "_s + profile); }
    void setAutoConnect(const QString &profile, bool autoConnect) override
    {
        called(u"auto %1 %2"_s.arg(profile).arg(autoConnect));
    }
    void close() override { called(u"close"_s); }
    void watchSwitch(bool watch) override
    {
        called(watch ? u"watch"_s : u"unwatch"_s);
        watchesSwitch = watch;
        if (watch)
            events.switched(on);
    }
    bool turn(bool wanted) override
    {
        called(u"turn %1"_s.arg(wanted));
        return allowsSwitch;
    }
    QString connect(const QString &ssid, const QString &password, bool autoConnect, bool hidden) override
    {
        const std::lock_guard lock(m_mutex);
        joined.append(u"%1 %2 %3 %4"_s.arg(ssid, password).arg(autoConnect).arg(hidden));
        return joinError;
    }
    void disconnect() override
    {
        const std::lock_guard lock(m_mutex);
        joined.append(u"disconnect"_s);
    }

    // The calls so far. They arrive from another thread.
    QStringList made() const
    {
        const std::lock_guard lock(m_mutex);
        return calls;
    }
    int count(const QString &call) const
    {
        const std::lock_guard lock(m_mutex);
        return int(calls.count(call));
    }
    void turned(bool isOn)
    {
        on = isOn;
        events.switched(isOn);
    }

    Events events;
    Scan scanResult = Scan::Started;
    QList<WifiNetwork> found{CAFE, HIDDEN, HOME, NEIGHBOUR};
    bool on = true;
    bool allowsSwitch = true;
    bool watchesSwitch = false;
    QString joinError;
    QStringList joined;
    QStringList calls;
    QSet<Qt::HANDLE> threads;

private:
    void called(const QString &call)
    {
        const std::lock_guard lock(m_mutex);
        calls.append(call);
        threads.insert(QThread::currentThreadId());
    }

    mutable std::mutex m_mutex;
};

QStringList names(const WifiNetworkList *networks)
{
    QStringList names;
    for (const WifiNetwork &network : networks->rows())
        names.append(network.ssid);
    return names;
}

} // namespace

class TestNetwork : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_wifi = std::make_unique<WifiNetworks>(
            [this](const WifiService::Events &events) { return m_windows = std::make_shared<FakeWifi>(events); });
    }

    void theListUpdatesItsRowsInPlace()
    {
        WifiNetworkList list;
        list.update({CAFE, HIDDEN, HOME, NEIGHBOUR});
        QCOMPARE(names(&list), QStringList({u"Home"_s, u"Neighbour"_s, u"Cafe"_s, QString()}));
        const auto value = [&](int row, const QByteArray &role) {
            return list.data(list.index(row), list.roleNames().key(role));
        };
        QCOMPARE(value(0, "known"_ba), QVariant(true));
        QCOMPARE(value(0, "hidden"_ba), QVariant(false));
        QCOMPARE(value(3, "hidden"_ba), QVariant(true));
        QCOMPARE(value(3, "known"_ba), QVariant(false));

        QSignalSpy inserted(&list, &QAbstractItemModel::rowsInserted);
        QSignalSpy moved(&list, &QAbstractItemModel::rowsMoved);
        QSignalSpy counted(&list, &WifiNetworkList::countChanged);
        WifiNetwork nearer = CAFE;
        nearer.quality = 95;
        list.update({nearer, NEIGHBOUR});
        QCOMPARE(names(&list), QStringList({u"Cafe"_s, u"Neighbour"_s}));
        QCOMPARE(value(0, "quality"_ba), QVariant(95));
        QCOMPARE(inserted.size(), 0);
        QCOMPARE(moved.size(), 1);
        QCOMPARE(counted.size(), 1);
    }

    void watchingReadsTheListAndScans()
    {
        m_wifi->setWatching(true);
        QTRY_COMPARE(names(m_wifi->networks()), QStringList({u"Home"_s, u"Neighbour"_s, u"Cafe"_s, QString()}));
        QCOMPARE(m_windows->count(u"scan"_s), 1);
        QVERIFY(m_wifi->scanning() && m_wifi->available() && m_wifi->enabled());

        m_windows->found = {HOME};
        const int reads = m_windows->count(u"networks"_s);
        m_windows->events.notified(wlan_notification_acm_scan_complete);
        QTRY_COMPARE(names(m_wifi->networks()), QStringList(u"Home"_s));
        QVERIFY(!m_wifi->scanning());
        settle();
        QCOMPARE(m_windows->count(u"networks"_s), reads + 1);

        // An adapter can return an empty list for a moment
        m_windows->found = {};
        m_windows->events.notified(wlan_notification_acm_scan_list_refresh);
        settle();
        QCOMPARE(names(m_wifi->networks()), QStringList(u"Home"_s));
    }

    void withoutAnAdapterNothingIsAnError()
    {
        m_windows->scanResult = Scan::NoAdapter;
        m_wifi->setWatching(true);
        QTRY_VERIFY(!m_wifi->scanning());
        QVERIFY(!m_wifi->available());
        QCOMPARE(m_wifi->error(), QString());
    }

    void aHandlerThatScansOnEachChangeScansOnce_data()
    {
        QTest::addColumn<Scan>("result");
        QTest::newRow("with an adapter") << Scan::Started;
        QTest::newRow("without one") << Scan::NoAdapter;
    }
    void aHandlerThatScansOnEachChangeScansOnce()
    {
        QFETCH(Scan, result);
        m_windows->scanResult = result;
        connect(m_wifi.get(), &WifiNetworks::stateChanged, m_wifi.get(), &WifiNetworks::scan);
        m_wifi->setWatching(true);
        // Windows reports the end of a scan long after its start
        QTRY_COMPARE(m_windows->count(u"scan"_s), 1);
        QTRY_VERIFY(result == Scan::Started ? m_wifi->available() : !m_wifi->scanning());
        m_windows->events.notified(wlan_notification_acm_scan_complete);
        settle();
        QCOMPARE(m_windows->count(u"scan"_s), 1);
    }

    void theSwitchFollowsWindowsAndChangesIt()
    {
        m_windows->scanResult = Scan::AccessDenied;
        m_wifi->setWatching(true);
        QTRY_COMPARE(m_wifi->error(), u"accessDenied"_s);
        QCOMPARE(m_wifi->networks()->count(), 0);
        QVERIFY(m_windows->watchesSwitch);

        m_wifi->setEnabled(false);
        QTRY_COMPARE(m_windows->count(u"turn 0"_s), 1);
        m_windows->turned(false);
        QTRY_VERIFY(!m_wifi->enabled());
        QCOMPARE(m_wifi->error(), QString());

        // Opening the popup doesn't start a scan while Wi-Fi is off
        m_wifi->setWatching(false);
        m_wifi->setWatching(true);
        settle();
        QCOMPARE(m_windows->count(u"scan"_s), 1);

        m_windows->turned(true);
        QTRY_COMPARE(m_windows->count(u"scan"_s), 2);
        QVERIFY(m_wifi->enabled());
        m_wifi->setWatching(false);
        QTRY_COMPARE(m_windows->made().last(), u"close"_s);
        QVERIFY(!m_windows->watchesSwitch);

        m_windows->allowsSwitch = false;
        testkit::expectLog(QtWarningMsg, u"radioDenied"_s);
        m_wifi->setEnabled(false);
        QTRY_COMPARE(m_wifi->error(), u"radioDenied"_s);
    }

    void aWrongPasswordIsAnError()
    {
        m_windows->joinError = u"invalidCredential"_s;
        QList<QPair<bool, QString>> seen;
        connect(m_wifi.get(), &WifiNetworks::stateChanged, this,
                [&] { seen.append({m_wifi->connecting(), m_wifi->error()}); });
        m_wifi->connectTo(u"Neighbour"_s, u"hunter22"_s, false);
        QCOMPARE(m_wifi->connectingTo(), u"Neighbour"_s);
        // One at a time
        m_wifi->connectTo(u"Home"_s, {}, true);
        testkit::expectLog(QtWarningMsg, u"invalidCredential"_s);
        QTRY_VERIFY(!m_wifi->connecting());
        QCOMPARE(m_windows->joined, QStringList(u"Neighbour hunter22 0 0"_s));
        QCOMPARE(seen, (QList<QPair<bool, QString>>{{true, {}}, {false, u"invalidCredential"_s}}));
    }

    void aHiddenNetworkIsJoinedByItsName()
    {
        m_wifi->connectHidden(u"Attic"_s, u"secret"_s, true);
        QVERIFY(m_wifi->connecting());
        QCOMPARE(m_wifi->connectingTo(), QString());
        QTRY_VERIFY(!m_wifi->connecting());
        QCOMPARE(m_windows->joined, QStringList(u"Attic secret 1 1"_s));
        QCOMPARE(m_wifi->error(), QString());
    }

    void changesUseTheSavedProfile()
    {
        m_wifi->forget(u"Neighbour"_s);
        m_wifi->forget(u"Home"_s);
        m_wifi->setAutoConnect(u"Home"_s, false);
        const auto changes = [this] { return m_windows->made().filter(QRegularExpression(u"^(forget|auto)"_s)); };
        QTRY_COMPARE(changes(), QStringList({u"forget Home"_s, u"auto Home 0"_s}));
        // The popup was closed, so the service is closed as well
        QTRY_COMPARE(m_windows->made().last(), u"close"_s);
        QCOMPARE(m_windows->joined, QStringList());

        // Windows disconnects from the current network
        m_wifi->setWatching(true);
        QTRY_VERIFY(m_wifi->networks()->count() > 0);
        m_wifi->setAutoConnect(u"Home"_s, true);
        QTRY_COMPARE(m_windows->joined, QStringList(u"Home  1 0"_s));
    }

    void itAsksWindowsOnOneThreadAndLetsGoThere()
    {
        m_wifi->setWatching(true);
        m_wifi->forget(u"Home"_s);
        m_wifi->setWatching(false);
        // Once when the popup was closed, and again after the change
        QTRY_COMPARE(m_windows->count(u"close"_s), 2);
        QCOMPARE(m_windows->threads.size(), 1);
        QVERIFY(!m_windows->threads.contains(QThread::currentThreadId()));
        const std::weak_ptr<FakeWifi> windows = std::exchange(m_windows, nullptr);
        m_wifi.reset();
        QTRY_VERIFY(windows.expired());
    }

private:
    // Waits until the worker and the GUI thread are idle
    static void settle() { QTest::qWait(50); }

    std::shared_ptr<FakeWifi> m_windows;
    std::unique_ptr<WifiNetworks> m_wifi;
};

YASB_TEST(TestNetwork)
#include "tst_network.moc"
