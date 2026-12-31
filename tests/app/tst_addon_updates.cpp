#include "addons/addon_settings.h"
#include "addons/fake_web.h"
#include "app/addon_updates.h"
#include "core/json_file.h"
#include "core/settings.h"
#include "win/shell/toast.h"

#include <notificationactivationcallback.h>
#include <winrt/base.h>

namespace {

struct Checked
{
    const testkit::Home home;
    testkit::FakeWeb web;
    QStringList told;
    AddonUpdates updates{[this] { return std::make_shared<addons::Installer>(web.web(), testkit::stoppedBar()); },
                         [this](const QString &title, const QString &) { told.append(title); }};

    Checked()
    {
        web.publish(u"a.note"_s, u"widget"_s, {1});
        addons::Installer(web.web(), testkit::stoppedBar())
            .installRelease(web.entry(), addons::Repository::release(web.entry()));
        web.takeAsked();
    }

    static QString file() { return paths::appData(u"addons/update_check.json"_s); }
    // Sets the time since the last check
    static void setAge(int minutes)
    {
        QJsonObject state = readJson(file());
        state[u"checked"_s] = QDateTime::currentSecsSinceEpoch() - minutes * 60;
        writeJson(file(), state);
    }
    bool check()
    {
        updates.check();
        const bool started = updates.isChecking();
        return QTest::qWaitFor([this] { return !updates.isChecking(); }) && started;
    }
};

} // namespace

class TestAddonUpdates : public QObject
{
    Q_OBJECT

    const QUuid m_activator = QUuid::createUuid();

private Q_SLOTS:
    void initTestCase()
    {
        const QLatin1StringView own(settings::TOAST_ACTIVATOR);
        QCOMPARE(QUuid::fromString(own).toString(QUuid::WithoutBraces).toUpper(), own);
        win::setToastActivator(m_activator);
    }

    void theText()
    {
        QList<AddonUpdate> updates;
        const auto add = [&](const QString &title) {
            updates.append({title, title, 2});
            return AddonUpdates::textFor(updates);
        };
        QCOMPARE(add(u"Notes"_s), std::pair(u"Addon update available"_s, u"Version 2 of Notes is ready to install."_s));
        QCOMPARE(add(u"Clock"_s).second, u"Notes and Clock have updates ready to install."_s);
        QCOMPARE(add(u"Todo"_s).second, u"Notes, Clock and Todo have updates ready to install."_s);
        add(u"Orbit"_s);
        QCOMPARE(add(u"Media"_s), std::pair(u"5 addon updates available"_s,
                                            u"Notes, Clock and 3 more have updates ready to install."_s));
    }

    void eachUpdateIsToldOnce()
    {
        testkit::failOnWarnings();
        Checked c;
        QVERIFY(c.check());
        QVERIFY(c.told.isEmpty());
        c.web.publish(u"a.note"_s, u"widget"_s, {1, 2});
        // There is no second check within an hour, even if YASB was restarted
        QVERIFY(!c.check());
        c.setAge(60);
        QVERIFY(c.check());
        QCOMPARE(c.told, QStringList{u"Addon update available"_s});
        c.setAge(60);
        QVERIFY(c.check());
        QCOMPARE(c.told.size(), 1);
        // A failed check keeps the old results, and the next check tries again
        c.setAge(60);
        c.web.setOffline(true);
        const QByteArray before = testkit::read(c.file());
        QVERIFY(c.check());
        QCOMPARE(testkit::read(c.file()), before);
        c.web.setOffline(false);
        c.web.publish(u"a.note"_s, u"widget"_s, {1, 2, 3});
        QVERIFY(c.check());
        QCOMPARE(c.told.size(), 2);
        c.setAge(60);
        addons::Settings{.checkUpdates = false}.save();
        QVERIFY(!c.check());
    }

    // Does the same as Windows after a click, but without a notification
    void aClickReachesYasb()
    {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        int clicks = 0;
        QObject owner;
        win::onToast(u"test"_s, &owner, [&] { ++clicks; });
        background::start([this] {
            winrt::com_ptr<INotificationActivationCallback> callback;
            winrt::check_hresult(
                CoCreateInstance(GUID(m_activator), nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(callback.put())));
            callback->Activate(L"YASB", L"nothing", nullptr, 0);
            callback->Activate(L"YASB", L"test", nullptr, 0);
        });
        QTRY_COMPARE(clicks, 1);
    }
};

YASB_TEST(TestAddonUpdates)
#include "tst_addon_updates.moc"
