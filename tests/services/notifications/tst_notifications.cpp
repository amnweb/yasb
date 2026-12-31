#include "icons/icon_service.h"
#include "services/notifications/notification_center.h"
#include "services/notifications/toast_activation.h"
#include "services/notifications/toast_images.h"
#include "support/testing.h"

namespace {

constexpr qint64 CREATED = 1792756800000;

QString toast(const QString &content, const QString &attributes = {},
              const QString &bindingTemplate = u"ToastGeneric"_s)
{
    return u"<toast %1><visual><binding template='%2'>%3</binding></visual></toast>"_s.arg(attributes, bindingTemplate,
                                                                                           content);
}

ToastContent parsed(const QString &content, const QString &attributes = {},
                    const QString &bindingTemplate = u"ToastGeneric"_s)
{
    return ToastContent::parse(toast(content, attributes, bindingTemplate)).value_or(ToastContent());
}

Notification notification(quint32 id, const QString &app, const QStringList &texts)
{
    return {.id = id, .app = {app, app.section(u'.', 0, 0), {}}, .time = CREATED, .texts = texts};
}

QString plain(const QString &source, const NotificationApp &)
{
    return source;
}

// Stands in for Windows
class FakeNotifications : public NotificationService
{
public:
    FakeNotifications() = default;
    void refresh() override { calls.append(u"refresh"_s); }
    void clearAll() override { calls.append(u"clear all"_s); }
    void clearApp(const QString &appId) override { calls.append(u"clear "_s + appId); }
    void remove(quint32 id) override { calls.append(u"remove %1"_s.arg(id)); }
    void open(const Notification &notification) override { calls.append(u"open %1"_s.arg(notification.id)); }
    void tellCount(int count) { setCount(count); }
    void tell(const QList<Notification> &list, bool allowed = true) { setNotifications(list, allowed); }

    QStringList calls;
};

} // namespace

class TestNotifications : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // The content of notifications

    void theTextsAreWhatWindowsLists()
    {
        const ToastContent content = parsed(
            u"<text> Title </text><text/><text>Body</text><group><subgroup><text>In a group</text></subgroup>"
            "</group><text placement='attribution'>via www.youtube.com</text>"_s,
            u"launch='id=1' activationType='protocol'"_s);
        QCOMPARE(content.texts, QStringList({u"Title"_s, u"Body"_s}));
        QCOMPARE(content.attribution, u"via www.youtube.com"_s);
        QCOMPARE(content.launch, u"id=1"_s);
        QCOMPARE(content.activation, u"protocol"_s);
        QCOMPARE(parsed(u"<text>Title</text>"_s).activation, u"foreground"_s);
    }
    void imagesAreFoundByTheirPlacement()
    {
        const ToastContent content = parsed(
            u"<image src='inline'/><image src='second'/><image placement='hero' src='hero'/>"
            "<image placement='appLogoOverride' hint-crop='circle' src='logo'/>"_s);
        QCOMPARE(content.logo, u"logo"_s);
        QVERIFY(content.logoIsCircle);
        QCOMPARE(content.hero, u"hero"_s);
        QCOMPARE(content.image, u"inline"_s);
        const ToastContent without = parsed(u"<text>No pictures</text>"_s);
        QVERIFY(without.logo.isEmpty() && without.hero.isEmpty() && without.image.isEmpty());
    }
    void theImageOfAWindows8TemplateIsTheLogo()
    {
        const ToastContent content = parsed(u"<image id='1' src='icon'/><text id='1'>Hi</text>"_s, {},
                                            u"ToastImageAndText02"_s);
        QCOMPARE(content.logo, u"icon"_s);
        QVERIFY(content.hero.isEmpty() && content.image.isEmpty());
    }
    void theTimeAnAppGivesIsRead_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<qint64>("time");
        QTest::newRow("utc") << u"2026-10-23T12:00:00Z"_s << CREATED;
        QTest::newRow("offset") << u"2026-10-23T14:00:00+02:00"_s << CREATED;
        QTest::newRow("none means utc") << u"2026-10-23T12:00:00"_s << CREATED;
        QTest::newRow("fraction") << u"2026-10-23T12:00:00.25Z"_s << CREATED + 250;
        QTest::newRow("not a time") << u"yesterday"_s << qint64(0);
    }
    void theTimeAnAppGivesIsRead()
    {
        QFETCH(QString, text);
        QFETCH(qint64, time);
        const QDateTime read = parsed({}, u"displayTimestamp='%1'"_s.arg(text)).time;
        QCOMPARE(read.isValid() ? read.toMSecsSinceEpoch() : 0, time);
    }
    void brokenXmlIsNoContent()
    {
        QVERIFY(!ToastContent::parse({}));
        QVERIFY(!ToastContent::parse(u"<toast><visual>"_s));
    }

    // Matching notifications with their content

    void eachNotificationGetsItsOwnContent()
    {
        QList<Notification> list{notification(1, u"mail"_s, {u"Hi"_s}), notification(2, u"mail"_s, {u"Hi"_s}),
                                 notification(3, u"mail"_s, {u"Other"_s}), notification(4, {}, {u"Hi"_s}),
                                 notification(5, u"chat"_s, {u"Hi"_s})};
        QStringList asked;
        const auto history = [&asked](const QString &app, qsizetype count) {
            asked.append(u"%1 %2"_s.arg(app).arg(count));
            if (app != u"mail"_s)
                return QList<ToastContent>();
            return QList{parsed(u"<text>Hi</text><image src='a.png'/>"_s, u"launch='first'"_s),
                         parsed(u"<text>Hi</text>"_s, u"launch='second' displayTimestamp='2026-10-23T11:00:00Z'"_s)};
        };
        addContents(list, history, plain);
        QCOMPARE(asked, QStringList({u"mail 3"_s, u"chat 1"_s}));
        QStringList launches;
        for (const Notification &item : list)
            launches.append(item.content.launch);
        QCOMPARE(launches, QStringList({u"first"_s, u"second"_s, {}, {}, {}}));
        QCOMPARE(list[0].content.image, u"a.png"_s);
        QCOMPARE(list[0].time, CREATED);
        QCOMPARE(list[1].time, CREATED - 3600000);
    }

    // Images

    void aFileHasToBeOnADrive()
    {
        const QString picture = file(u"my picture.png"_s);
        const QString native = QDir::toNativeSeparators(picture);
        const ToastImages images;
        QCOMPARE(images.file(QUrl::fromLocalFile(picture).toString(QUrl::FullyEncoded)), native);
        QCOMPARE(images.file(u"file:///"_s + QString::fromLatin1(QUrl::toPercentEncoding(native))), native);
        QCOMPARE(images.file(picture), native);
        QCOMPARE(images.file(native), native);
        QCOMPARE(images.file(QUrl::fromLocalFile(m_folder.filePath(u"missing.png"_s)).toString()), QString());
        QCOMPARE(images.file(QUrl::fromLocalFile(m_folder.path()).toString()), QString());
    }
    void otherSourcesAreRefused_data()
    {
        QTest::addColumn<QString>("source");
        for (const char *source :
             {"", "https://example.com/a.png", "file://server/share/a.png", "file:////server/share/a.png",
              "file:///%5C%5Cserver%5Cshare%5Ca.png", R"(\\server\share\a.png)", "//server/share/a.png",
              "file:///%5C%5C%3F%5CUNC%5Cserver%5Cshare%5Ca.png", "a.png", "C:a.png", "ms-resource:a",
              "data:image/png,a"})
            QTest::newRow(source) << QString::fromLatin1(source);
    }
    void otherSourcesAreRefused()
    {
        QFETCH(QString, source);
        QCOMPARE(ToastImages().file(source), QString());
    }
    void imagesOfAPackageStayInItsFolders()
    {
        const QString logo = file(u"app/Assets/logo.png"_s), photo = file(u"data/photo.png"_s);
        file(u"outside.png"_s);
        file(u"app-secret/x.png"_s);
        const ToastImages images{.package = [this] { return m_folder.filePath(u"app"_s); },
                                 .data = m_folder.filePath(u"data"_s)};
        QCOMPARE(images.file(u"ms-appx:///Assets/logo.png"_s), QDir::toNativeSeparators(logo));
        QCOMPARE(images.file(u"ms-appx:///../outside.png"_s), QString());
        QCOMPARE(images.file(u"ms-appx:///..%5Coutside.png"_s), QString());
        QCOMPARE(images.file(u"ms-appx:///../app-secret/x.png"_s), QString());
        QCOMPARE(images.file(u"ms-appdata:///local/photo.png"_s), QDir::toNativeSeparators(photo));
        QCOMPARE(images.file(u"ms-appdata:///roaming/photo.png"_s), QString());
        QCOMPARE(images.file(u"ms-appdata:///local/../outside.png"_s), QString());
        // The app isn't packaged
        QCOMPARE(ToastImages().file(u"ms-appx:///Assets/logo.png"_s), QString());
        QCOMPARE(ToastImages().file(u"ms-appdata:///local/photo.png"_s), QString());
        QCOMPARE(ToastImages{.package = [] { return QString(); }}.file(u"ms-appx:///Windows/win.ini"_s), QString());
    }
    void anImageOfTheWebIsTheOneWindowsDownloaded()
    {
        const QString photo = file(u"downloads/1.jpg"_s), outside = file(u"outside.jpg"_s);
        const ToastImages images{
            .downloads = m_folder.filePath(u"downloads"_s), .downloaded = [&](const QString &url) {
                return url.endsWith(u"photo.jpg?x=1"_s) ? photo : url.endsWith(u"outside.jpg"_s) ? outside : QString();
            }};
        QCOMPARE(images.file(u"https://cdn.example.com/photo.jpg?x=1"_s), QDir::toNativeSeparators(photo));
        QCOMPARE(images.file(u"https://cdn.example.com/other.jpg"_s), QString());
        QCOMPARE(images.file(u"https://cdn.example.com/outside.jpg"_s), QString());
    }

    // Clicks

    void onlyLinksAreOpened_data()
    {
        QTest::addColumn<QString>("launch");
        QTest::addColumn<bool>("link");
        QTest::newRow("web") << u"https://example.com"_s << true;
        QTest::newRow("app") << u"ms-settings:display"_s << true;
        QTest::newRow("file") << u"FILE:///C:/Windows/notepad.exe"_s << false;
        QTest::newRow("path") << uR"(C:\Windows\notepad.exe)"_s << false;
        QTest::newRow("share") << uR"(\\server\share\a.exe)"_s << false;
        QTest::newRow("program") << u"notepad"_s << false;
        QTest::newRow("empty") << QString() << false;
    }
    void onlyLinksAreOpened()
    {
        QFETCH(QString, launch);
        QTEST(isLink(launch), "link");
    }
    void eachAppOfAPackageHasItsOwnActivator()
    {
        const auto app = [](const QByteArray &id, const QByteArray &activator) {
            return "<Application Id='" + id + "'><Extensions>"
                   + (activator.isEmpty() ? ""
                                          : "<desktop:Extension Category='windows.toastNotificationActivation'>"
                                            "<desktop:ToastNotificationActivation ToastActivatorCLSID='"
                                                + activator + "'/></desktop:Extension>")
                   + "</Extensions></Application>";
        };
        const QByteArray start = "<Package xmlns='http://schemas.microsoft.com/appx/manifest/foundation/windows10' "
                                 "xmlns:desktop='http://schemas.microsoft.com/appx/manifest/desktop/windows10'>"
                                 "<Applications>",
                         end = "</Applications></Package>";
        QVERIFY(testkit::write(m_folder.filePath(u"pack/AppxManifest.xml"_s),
                               start + app("Cli", {}) + app("Main", "bebd6a5e-1b14-4a57-a195-c772d28b6d15")
                                   + app("Launcher", "18a68f64-72dd-42ce-a75d-edbdac226f5d") + app("Bad", "x") + end));
        QVERIFY(testkit::write(m_folder.filePath(u"broken/AppxManifest.xml"_s), "<unclosed>"));
        const QString folder = m_folder.filePath(u"pack"_s);
        QCOMPARE(manifestActivator(folder, u"Main"_s), QUuid(u"bebd6a5e-1b14-4a57-a195-c772d28b6d15"_s));
        QCOMPARE(manifestActivator(folder, u"Launcher"_s), QUuid(u"18a68f64-72dd-42ce-a75d-edbdac226f5d"_s));
        for (const QString &none : {u"Cli"_s, u"Bad"_s, u"Other"_s, QString()})
            QVERIFY(manifestActivator(folder, none).isNull());
        QVERIFY(manifestActivator(m_folder.filePath(u"broken"_s), u"Main"_s).isNull());
        QVERIFY(manifestActivator(m_folder.filePath(u"missing"_s), u"Main"_s).isNull());
        QVERIFY(manifestActivator({}, u"Main"_s).isNull());
    }

    // The data for QML

    void qmlGetsPlainEntries()
    {
        FakeNotifications windows;
        windows.tellCount(3);
        NotificationCenter center(windows);
        QCOMPARE(windows.calls, QStringList{u"refresh"_s});
        QCOMPARE(center.count(), 3);
        Notification mail = notification(4000000000, u"Mail.App"_s, {u"Title"_s, u"Line 1"_s, u"Line 2"_s});
        mail.content = {.attribution = u"via Mail"_s, .logo = uR"(C:\Art\logo.png)"_s, .logoIsCircle = true};
        windows.tell({mail, notification(8, {}, {})});
        const QVariantMap first = center.notifications().value(0).toMap(),
                          second = center.notifications().value(1).toMap();
        QCOMPARE(first[u"id"_s].toLongLong(), 4000000000);
        QCOMPARE(first[u"appId"_s], u"Mail.App"_s);
        QCOMPARE(first[u"appName"_s], u"Mail"_s);
        QCOMPARE(first[u"title"_s], u"Title"_s);
        QCOMPARE(first[u"body"_s], u"Line 1\nLine 2"_s);
        QCOMPARE(first[u"attribution"_s], u"via Mail"_s);
        QCOMPARE(first[u"time"_s].toLongLong(), CREATED);
        QCOMPARE(first[u"logo"_s], u"file:///C:/Art/logo.png"_s);
        QVERIFY(first[u"logoCircle"_s].toBool());
        QVERIFY(first[u"icon"_s].toString().startsWith(u"image://icon/app/"_s));
        QCOMPARE(first[u"hero"_s], QString());
        QCOMPARE(second[u"title"_s], QString());
        QCOMPARE(second[u"icon"_s], QString());
        // A second widget has the notifications immediately
        QCOMPARE(NotificationCenter(windows).notifications().size(), 2);
    }
    void noAccessIsNotAnEmptyList()
    {
        FakeNotifications windows;
        NotificationCenter center(windows);
        QVERIFY(center.allowed());
        windows.tell({}, false);
        QVERIFY(!center.allowed() && center.notifications().isEmpty());
    }
    void whatTheUserDoesReachesWindows()
    {
        FakeNotifications windows;
        NotificationCenter center(windows);
        windows.tell({notification(4000000000, u"Mail.App"_s, {u"Hi"_s})});
        windows.calls.clear();
        center.activate(4000000000);
        center.activate(5);
        center.dismiss(4000000000);
        center.clearApp(u"Mail.App"_s);
        center.clearAll();
        QCOMPARE(windows.calls,
                 QStringList({u"open 4000000000"_s, u"remove 4000000000"_s, u"clear Mail.App"_s, u"clear all"_s}));
    }
    void onlyAChangedCountIsTold()
    {
        FakeNotifications windows;
        NotificationCenter center(windows);
        const QSignalSpy changes(&center, &NotificationCenter::countChanged);
        windows.tellCount(2);
        windows.tellCount(2);
        QCOMPARE(changes.count(), 1);
        QCOMPARE(center.count(), 2);
    }
    void iconsAreAskedForAgainOnceLoaded()
    {
        FakeNotifications windows;
        NotificationCenter center(windows);
        windows.tell({notification(1, u"Mail.App"_s, {u"Hi"_s})});
        const QSignalSpy changes(&center, &NotificationCenter::notificationsChanged);
        emit IconService::instance().changed();
        QCOMPARE(changes.count(), 1);
        windows.tell({notification(1, {}, {u"Hi"_s})});
        emit IconService::instance().changed();
        QCOMPARE(changes.count(), 2);
    }
    void allWidgetsShowTheSame()
    {
        FakeNotifications windows;
        NotificationCenter first(windows), second(windows);
        windows.tell({notification(1, u"Mail.App"_s, {u"A"_s})});
        QCOMPARE(first.notifications(), second.notifications());
        windows.tell({});
        QVERIFY(first.notifications().isEmpty() && second.notifications().isEmpty());
    }

private:
    // Creates a file and returns its path
    QString file(const QString &name) const
    {
        const QString path = m_folder.filePath(name);
        return testkit::write(path, "x") ? QFileInfo(path).canonicalFilePath() : QString();
    }

    QTemporaryDir m_folder;
};

YASB_TEST(TestNotifications)
#include "tst_notifications.moc"
