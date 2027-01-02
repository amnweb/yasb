#include "services/windows_desktops/virtual_desktops.h"
#include "support/testing.h"
#include "win/shell/virtual_desktop_interfaces.h"

#include <QAbstractEventDispatcher>

#include <winrt/base.h>

namespace {

const HWND WINDOW = reinterpret_cast<HWND>(0x1234);

// The fake state of Explorer. The service uses it on its own thread, and the test on the main thread.
struct Explorer
{
    std::mutex mutex;
    QList<win::VirtualDesktop> desktops = {{QUuid::createUuid(), u"Dev"_s, true}, {QUuid::createUuid(), {}, false}};
    qsizetype current = 0;
    std::optional<win::Pinned> pinned = win::Pinned();
    QStringList calls;
    HRESULT error = S_OK;
    bool listens = true;
    bool silent = false;
    int attempts = 0;
    int connections = 0;
    int reads = 0;
    std::function<void()> changed;
};

class FakeDesktops : public win::VirtualDesktops
{
public:
    explicit FakeDesktops(Explorer *explorer)
        : e(explorer)
    {
    }

    ~FakeDesktops() override
    {
        const std::lock_guard lock(e->mutex);
        --e->connections;
    }

    bool listen() override
    {
        const auto lock = answer();
        return e->listens;
    }
    int interfaces() const override { return 0; }
    QList<win::VirtualDesktop> all() override
    {
        const auto lock = answer();
        ++e->reads;
        return e->desktops;
    }
    QUuid current() override
    {
        const auto lock = answer();
        return e->desktops[e->current].id;
    }
    std::optional<win::Pinned> pinned(HWND) override
    {
        const auto lock = answer();
        return e->pinned;
    }
    void switchTo(const QUuid &desktop) override
    {
        const auto lock = answer();
        e->current = indexOf(desktop);
        tell();
    }
    QUuid create() override
    {
        const auto lock = answer();
        e->desktops.append({QUuid::createUuid(), {}, false});
        tell();
        return e->desktops.last().id;
    }
    void remove(const QUuid &desktop, const QUuid &other) override
    {
        const auto lock = answer();
        const QUuid current = e->desktops[e->current].id;
        e->calls.append(u"remove %1 for %2"_s.arg(indexOf(desktop) + 1).arg(indexOf(other) + 1));
        e->desktops.remove(indexOf(desktop));
        e->current = indexOf(current == desktop ? other : current);
        tell();
    }
    void rename(const QUuid &desktop, const QString &name) override
    {
        const auto lock = answer();
        e->desktops[indexOf(desktop)].name = name;
        tell();
    }
    void setWallpaper(const QUuid &desktop, const QString &path) override
    {
        const auto lock = answer();
        e->calls.append(u"wallpaper %1 %2"_s.arg(indexOf(desktop) + 1).arg(path));
    }
    void setWallpaperOfAll(const QString &path) override
    {
        const auto lock = answer();
        e->calls.append(u"wallpaper all "_s + path);
    }
    void move(HWND window, const QUuid &desktop) override
    {
        const auto lock = answer();
        e->calls.append(u"move %1 to %2"_s.arg(quintptr(window), 0, 16).arg(indexOf(desktop) + 1));
    }
    void pinWindow(HWND, bool pin) override
    {
        const auto lock = answer();
        e->pinned->window = pin;
    }
    void pinApp(HWND, bool pin) override
    {
        const auto lock = answer();
        e->pinned->app = pin;
    }

private:
    std::unique_lock<std::mutex> answer()
    {
        std::unique_lock lock(e->mutex);
        winrt::check_hresult(e->error);
        return lock;
    }
    qsizetype indexOf(const QUuid &desktop) const
    {
        return std::ranges::find(e->desktops, desktop, &win::VirtualDesktop::id) - e->desktops.begin();
    }
    void tell()
    {
        if (!e->silent)
            e->changed();
    }

    Explorer *e;
};

struct Fixture
{
    explicit Fixture(HRESULT error = S_OK, bool listens = true)
    {
        explorer->error = error;
        explorer->listens = listens;
        explorer->silent = !listens;
    }

    const std::shared_ptr<Explorer> explorer = std::make_shared<Explorer>();
    HWND front = WINDOW;
    std::shared_ptr<DesktopsService> service = std::make_shared<DesktopsService>(
        [explorer = explorer](std::function<void()> changed) {
            const std::lock_guard lock(explorer->mutex);
            ++explorer->attempts;
            winrt::check_hresult(explorer->error);
            explorer->changed = std::move(changed);
            ++explorer->connections;
            return std::make_unique<FakeDesktops>(explorer.get());
        },
        [this] { return front; });
    std::unique_ptr<VirtualDesktops> desktops = std::make_unique<VirtualDesktops>(service);

    ~Fixture()
    {
        desktops.reset();
        service.reset();
        // The thread of the service has finished its work, so everything has been logged
        QTRY_COMPARE(explorer.use_count(), 1L);
    }

    template<typename Work>
    auto locked(Work work)
    {
        const std::lock_guard lock(explorer->mutex);
        return work(*explorer);
    }
    QStringList calls()
    {
        return locked([](Explorer &e) { return e.calls; });
    }
    QStringList names() const
    {
        QStringList names;
        for (const QVariant &desktop : desktops->desktops())
            names.append(desktop.toMap()[u"name"_s].toString());
        return names;
    }
};

} // namespace

class TestVirtualDesktops : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theDesktopsAreRead()
    {
        Fixture f;
        // The constructor doesn't wait for Explorer
        QCOMPARE(f.desktops->current(), 0);
        QVERIFY(f.desktops->desktops().isEmpty());
        QTRY_COMPARE(f.desktops->current(), 1);
        QCOMPARE(f.desktops->desktops(),
                 (QVariantList{QVariantMap{{u"number"_s, 1}, {u"name"_s, u"Dev"_s}, {u"populated"_s, true}},
                               QVariantMap{{u"number"_s, 2}, {u"name"_s, QString()}, {u"populated"_s, false}}}));
        // The next widget has the desktops immediately
        QCOMPARE(VirtualDesktops(f.service).desktops(), f.desktops->desktops());
    }

    void aSlowExplorerDoesNotHoldUpTheBar()
    {
        Fixture f;
        QTRY_COMPARE(f.desktops->current(), 1);
        // These calls would never end if they waited for Explorer
        std::unique_lock busy(f.explorer->mutex);
        f.desktops->switchTo(2);
        f.desktops->readForeground();
        f.desktops->moveFrontWindowTo(2);
        busy.unlock();
        QTRY_COMPARE(f.desktops->current(), 2);
    }

    void switching()
    {
        Fixture f;
        QTRY_COMPARE(f.desktops->current(), 1);
        f.desktops->create();
        QTRY_COMPARE(f.desktops->desktops().size(), 3);
        for (const auto &[offset, number] : {std::pair(-1, 3), {1, 1}, {1, 2}, {-7, 1}}) {
            f.desktops->step(offset);
            QTRY_COMPARE(f.desktops->current(), number);
        }
        testkit::expectLog(QtWarningMsg, u"There is no desktop 4 to switch to"_s);
        f.desktops->switchTo(4);
    }

    void namingAndDeleting()
    {
        Fixture f;
        QTRY_COMPARE(f.desktops->current(), 1);
        f.desktops->rename(2, u" Chat "_s);
        QTRY_COMPARE(f.names(), (QStringList{u"Dev"_s, u"Chat"_s}));
        f.desktops->create();
        QTRY_COMPARE(f.desktops->desktops().size(), 3);
        f.desktops->switchTo(2);
        QTRY_COMPARE(f.desktops->current(), 2);
        // Removes the current desktop and switches to the previous one
        f.desktops->remove(0);
        QTRY_COMPARE(f.names(), (QStringList{u"Dev"_s, QString()}));
        QCOMPARE(f.desktops->current(), 1);
        f.desktops->remove(1);
        QTRY_COMPARE(f.names(), QStringList{QString()});
        QCOMPARE(f.calls(), (QStringList{u"remove 2 for 1"_s, u"remove 1 for 2"_s}));
        // The last desktop isn't removed
        f.desktops->remove(1);
        QTest::qWait(50);
        QCOMPARE(f.desktops->desktops().size(), 1);
    }

    void theWindowInFront()
    {
        Fixture f;
        QVERIFY(!f.desktops->hasWindow());
        QTRY_VERIFY(f.service->front().pinned.has_value());
        // Called when the menu opens. It doesn't wait.
        f.desktops->readForeground();
        QVERIFY(f.desktops->hasWindow() && !f.desktops->windowPinned() && !f.desktops->appPinned());
        // The menu has the focus now, but the entries still use the same window
        f.front = nullptr;
        f.desktops->toggleWindowPin();
        f.desktops->moveWindowTo(2);
        QTRY_COMPARE(f.calls(), QStringList{u"move 1234 to 2"_s});
        f.front = WINDOW;
        f.desktops->readForeground();
        QTRY_VERIFY(f.desktops->windowPinned());
        f.desktops->toggleAppPin();
        QTRY_VERIFY(f.desktops->appPinned());
        // The desktop or the taskbar is active
        f.front = nullptr;
        f.desktops->readForeground();
        QVERIFY(!f.desktops->hasWindow());
        f.desktops->moveFrontWindowTo(2);
        f.desktops->moveWindowTo(2);
        // A window that isn't shown in Alt+Tab
        f.front = WINDOW;
        f.locked([](Explorer &e) { e.pinned.reset(); });
        f.desktops->moveFrontWindowTo(2);
        QTest::qWait(50);
        QCOMPARE(f.calls().size(), 1);
    }

    void wallpapers()
    {
        Fixture f;
        QTRY_COMPARE(f.desktops->current(), 1);
        f.desktops->setWallpaper(2, QUrl(u"file:///C:/My%20images/a.jpg"_s));
        f.desktops->setWallpaperAll(QUrl(u"file:///C:/b.png"_s));
        QTRY_COMPARE(f.calls(), (QStringList{u"wallpaper 2 C:\\My images\\a.jpg"_s, u"wallpaper all C:\\b.png"_s}));
    }

    void explorerStartsAgain()
    {
        // Every problem is only logged once, although it retries twice per second
        testkit::failOnWarnings();
        testkit::expectLog(QtWarningMsg, u"Could not read the virtual desktops.*"_s);
        testkit::expectLog(QtWarningMsg, u"Explorer doesn't answer about virtual desktops.*"_s);
        testkit::expectLog(QtInfoMsg, u"Listening for changes of virtual desktops again"_s);
        Fixture f;
        QTRY_VERIFY(f.service->front().pinned.has_value());
        f.locked([](Explorer &e) { e.error = HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE); });
        // This happens after Explorer has sent its message to all windows
        f.service->request(u"try"_s, [](win::VirtualDesktops &) {});
        QTRY_COMPARE(f.locked([](Explorer &e) { return e.connections; }), 0);
        // The bar still shows the last known desktops
        QCOMPARE(f.desktops->desktops().size(), 2);
        const int attempts = f.locked([](Explorer &e) { return e.attempts; });
        QTRY_VERIFY(f.locked([](Explorer &e) { return e.attempts; }) >= attempts + 2);
        f.locked([](Explorer &e) {
            e.error = S_OK;
            e.current = 1;
        });
        QTRY_COMPARE(f.desktops->current(), 2);
    }

    void theMessageToAllWindowsIsOneCheck()
    {
        testkit::failOnWarnings();
        Fixture f;
        QTRY_COMPARE(f.desktops->current(), 1);
        const int before = f.locked([](Explorer &e) { return e.reads; });
        // Windows sends this message to every window of YASB, and Qt calls the filter twice for each
        MSG message{.message = RegisterWindowMessageW(L"TaskbarCreated")};
        for (int time = 0; time < 40; ++time) {
            qintptr result = 0;
            QCoreApplication::eventDispatcher()->filterNativeEvent("windows_generic_MSG"_ba, &message, &result);
        }
        QTRY_COMPARE(f.locked([](Explorer &e) { return e.reads; }), before + 1);
        QTest::qWait(150);
        QCOMPARE(f.locked([](Explorer &e) { return e.reads; }), before + 1);
    }

    void explorerThatTellsNothingIsAsked()
    {
        testkit::expectLog(QtWarningMsg, u"Explorer doesn't tell about changes.*"_s);
        Fixture f(S_OK, false);
        QTRY_COMPARE(f.desktops->current(), 1);
        f.locked([](Explorer &e) { e.current = 1; });
        QTRY_COMPARE(f.desktops->current(), 2);
    }

    void aWindowsThatYasbDoesNotKnow()
    {
        testkit::failOnWarnings();
        testkit::expectLog(QtWarningMsg, u"Virtual desktops don't work.*"_s);
        testkit::expectLog(QtWarningMsg, u"Could not create a desktop.*"_s);
        Fixture f(E_NOINTERFACE);
        QCOMPARE(f.desktops->current(), 0);
        f.desktops->step(1);
        f.desktops->remove(0);
        f.desktops->create();
    }

    void theInterfacesOfEachWindows()
    {
        const auto layouts = [](int build) {
            QList<int> builds;
            for (const win::explorer::Layout &layout : win::explorer::LAYOUTS) {
                if (win::explorer::canHave(layout, build))
                    builds.append(layout.build);
            }
            return builds;
        };
        // The layout of 23H2 would crash on 24H2 and later, although Explorer accepts its ID
        QCOMPARE(layouts(26100), QList<int>{26100});
        QCOMPARE(layouts(30000), QList<int>{26100});
        QCOMPARE(layouts(22631), (QList<int>{22631, 22621, 22449, 21313, 20231, 0}));
        // 22H2 uses the layout of 23H2 after some updates
        QCOMPARE(layouts(22621).first(), 22631);
        QCOMPARE(layouts(22000), (QList<int>{22631, 22621, 21313, 20231, 0}));
        QCOMPARE(layouts(19045), QList<int>{0});
    }

    // Reads the real Bluetooth status of this PC
    void explorerItself()
    {
        testkit::failOnWarnings();
        const auto service = std::make_shared<DesktopsService>();
        VirtualDesktops desktops(service);
        QTRY_VERIFY(desktops.current() > 0);
        QVERIFY(desktops.current() <= desktops.desktops().size());
        desktops.readForeground();
        QTest::qWait(100);
    }
};

YASB_TEST(TestVirtualDesktops)
#include "tst_virtual_desktops.moc"
