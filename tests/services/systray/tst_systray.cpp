#include "support/testing.h"

#include "services/systray/systray_model.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <shellapi.h>

namespace {

const QUuid VOLUME(u"7820ae73-23e3-4229-82c1-e41cb67d5b9c"_s);

QImage picture(int size = 16)
{
    QImage image(size, size, QImage::Format_ARGB32);
    image.fill(Qt::red);
    return image;
}

TrayMessage added(int window, const QString &program, const QUuid &guid = {})
{
    return {.kind = NIM_ADD,
            .flags = NIF_ICON | (guid.isNull() ? 0U : NIF_GUID),
            .window = HWND(qintptr(window)),
            .number = 1,
            .guid = guid,
            .program = u"C:\\%1.exe"_s.arg(program),
            .image = picture()};
}

QStringList tips(const IconList *icons)
{
    QStringList tips;
    for (const IconList::Icon &icon : icons->rows())
        tips.append(icon.tip);
    return tips;
}

} // namespace

// Uses its own icons, so that these tests don't use the taskbar or Explorer
class TestSystray : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        QDir(paths::appData(u"services/systray"_s)).removeRecursively();
        m_tray = std::make_unique<TrayIcons>();
    }
    void cleanup() { m_tray.reset(); }

    void aMessageOfTheShellIsRead()
    {
        // SHELLTRAYDATA: a signature, the message and NOTIFYICONDATA with 32-bit handles
        QByteArray data(8 + 956, '\0');
        const auto number = [&data](int at, quint32 value) { std::memcpy(data.data() + at, &value, sizeof value); };
        number(4, NIM_ADD);
        number(12, 0x1234);
        number(16, 7);
        number(20, NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_STATE | NIF_GUID);
        number(24, WM_APP + 5);
        const std::wstring tip = L"Volume:\r\n50 %";
        std::memcpy(data.data() + 32, tip.data(), tip.size() * sizeof(wchar_t));
        number(32 + 256, NIS_HIDDEN);
        number(32 + 256 + 4, NIS_HIDDEN);
        number(32 + 256 + 8 + 512, 4);
        const GUID guid = VOLUME;
        std::memcpy(data.data() + 32 + 256 + 8 + 512 + 4 + 128 + 4, &guid, sizeof guid);
        const auto message = TrayMessage::read(data, picture());
        QVERIFY(message);
        QCOMPARE(message->window, HWND(0x1234));
        QCOMPARE(message->number, 7U);
        QCOMPARE(message->callback, UINT(WM_APP + 5));
        QCOMPARE(message->tip, u"Volume:\n50 %"_s);
        QCOMPARE(message->state, DWORD(NIS_HIDDEN));
        QCOMPARE(message->version, 4U);
        QCOMPARE(message->guid, VOLUME);
        QCOMPARE(message->image, picture());
        // A different message, or incomplete data
        number(4, 99);
        QVERIFY(!TrayMessage::read(data));
        QVERIFY(!TrayMessage::read(QByteArrayView(data).first(20)));
    }

    void theListChangesInPlace()
    {
        IconList icons;
        icons.update({{1, u"1"_s, {}}, {2, u"2"_s, {}}, {3, u"3"_s, {}}});
        QSignalSpy moves(&icons, &QAbstractItemModel::rowsMoved), resets(&icons, &QAbstractItemModel::modelReset);
        icons.update({{3, u"3"_s, {}}, {1, u"new"_s, {}}, {4, u"4"_s, {}}});
        QCOMPARE(tips(&icons), QStringList({u"3"_s, u"new"_s, u"4"_s}));
        QCOMPARE(icons.data(icons.index(1), Qt::UserRole), 1);
        QVERIFY(!moves.isEmpty() && resets.isEmpty());
    }

    void iconsGoWhereTheyWereSaved()
    {
        save(R"({"C:\\b.exe": {"is_pinned": true, "index": 0}, "C:\\a.exe": {"is_pinned": false, "index": 1}})");
        m_tray->receive(added(1, u"new"_s));
        SystrayModel model;
        QTRY_COMPARE(tips(model.unpinnedIcons()), QStringList({u"new"_s}));
        m_tray->receive(added(2, u"a"_s));
        m_tray->receive(added(3, u"b"_s));
        QTRY_COMPARE(tips(model.pinnedIcons()), QStringList({u"b"_s}));
        QCOMPARE(tips(model.unpinnedIcons()), QStringList({u"a"_s, u"new"_s}));
        m_tray->receive({.kind = NIM_DELETE, .window = HWND(2), .number = 1});
        QTRY_COMPARE(tips(model.unpinnedIcons()), QStringList({u"new"_s}));
    }

    void hiddenIconsAreNotShown()
    {
        SystrayModel model;
        model.setHideIcons({u"Discord"_s});
        m_tray->receive(added(1, u"discord"_s));
        m_tray->receive(added(2, u"volume"_s, VOLUME));
        m_tray->receive(added(3, u"hidden"_s));
        m_tray->receive(added(4, u"shown"_s));
        const TrayMessage hide{.kind = NIM_MODIFY,
                               .flags = NIF_STATE,
                               .window = HWND(3),
                               .number = 1,
                               .state = NIS_HIDDEN,
                               .stateMask = NIS_HIDDEN};
        m_tray->receive(hide);
        QTRY_COMPARE(tips(model.unpinnedIcons()), QStringList({u"shown"_s}));
        model.setShowVolume(true);
        QCOMPARE(tips(model.unpinnedIcons()), QStringList({u"volume"_s, u"shown"_s}));
        // Only the bits in the mask are changed
        TrayMessage other = hide;
        other.state = 0;
        other.stateMask = NIS_SHAREDICON;
        m_tray->receive(other);
        QVERIFY(m_tray->find(3)->isHidden());
        other.stateMask = NIS_HIDDEN;
        m_tray->receive(other);
        QVERIFY(!m_tray->find(3)->isHidden());
    }

    void aMessageWithoutAnIconKeepsTheIcon()
    {
        m_tray->receive(added(1, u"a"_s));
        const QString url = m_tray->find(1)->url();
        // Most apps set the version directly after adding the icon and update the tooltip from time to time
        m_tray->receive({.kind = NIM_SETVERSION, .window = HWND(1), .number = 1, .version = 4});
        m_tray->receive({.kind = NIM_MODIFY, .flags = NIF_TIP, .window = HWND(1), .number = 1, .tip = u"Tip"_s});
        const TrayIcon *icon = m_tray->find(1);
        QCOMPARE(m_tray->icons().size(), 1);
        QCOMPARE(icon->tip(), u"Tip"_s);
        QCOMPARE(icon->data.version, 4U);
        QCOMPARE(icon->data.program, u"C:\\a.exe"_s);
        QCOMPARE(icon->url(), url);
        QSize size;
        TrayIconProvider provider;
        QCOMPARE(provider.requestImage(u"1/1"_s, &size, {}), picture());
        QCOMPARE(provider.requestImage(u"1/1"_s, &size, {24, 24}).size(), QSize(24, 24));
        QCOMPARE(size, QSize(16, 16));
        QCOMPARE(provider.requestImage(u"99/1"_s, &size, {}).pixelColor(0, 0).alpha(), 0);
        // An icon with a GUID stays the same if the app is restarted and has a new window
        m_tray->receive(added(5, u"b"_s, VOLUME));
        m_tray->receive(added(6, u"b"_s, VOLUME));
        QCOMPARE(m_tray->icons().size(), 2);
        QCOMPARE(m_tray->icons()[1].data.window, HWND(6));
    }

    void movingIconsSavesTheirOrder()
    {
        // An icon of an app that isn't running keeps its position between the others
        save(R"({"C:\\gone.exe": {"is_pinned": false, "index": 1}, "C:\\a.exe": {"is_pinned": false, "index": 0}})");
        SystrayModel model;
        for (const auto &[window, program] : {std::pair{1, u"a"_s}, {2, u"b"_s}, {3, u"c"_s}})
            m_tray->receive(added(window, program));
        QTRY_COMPARE(tips(model.unpinnedIcons()), QStringList({u"a"_s, u"b"_s, u"c"_s}));
        // The index includes the moved icon, so before c is the same as after b
        model.moveIcon(1, false, 2);
        QCOMPARE(tips(model.unpinnedIcons()), QStringList({u"b"_s, u"a"_s, u"c"_s}));
        QCOMPARE(saved(u"C:\\gone.exe"_s), u"false 1"_s);
        model.togglePinned(3);
        model.moveIcon(2, true, 0);
        QCOMPARE(tips(model.pinnedIcons()), QStringList({u"b"_s, u"c"_s}));
        QCOMPARE(tips(model.unpinnedIcons()), QStringList({u"a"_s}));
        QCOMPARE(saved(u"C:\\b.exe"_s), u"true 0"_s);
        QCOMPARE(saved(u"C:\\c.exe"_s), u"true 1"_s);
        // Pinned icons are on the bar, so the popup doesn't have to stay open for their menu
        model.click(3, Qt::RightButton);
        QVERIFY(!model.menuOpen());
        model.click(1, Qt::RightButton);
        QVERIFY(model.menuOpen());
    }

    void theMenuOfAnIconKeepsThePopupOpen_data()
    {
        QTest::addColumn<QList<TrayMenu::Desktop>>("desktops");
        QTest::addColumn<bool>("open");
        // The windows are checked every 100 ms
        const TrayMenu::Desktop own{GetCurrentProcessId()}, between{}, app{4321}, menu{4321, true},
            window{4321, false, true};
        const auto times = [](int count, const TrayMenu::Desktop &desktop) {
            return QList<TrayMenu::Desktop>(count, desktop);
        };
        QTest::newRow("before the menu") << times(5, own) + times(5, app) << true;
        QTest::newRow("menu") << times(3, app) + times(30, menu) << true;
        QTest::newRow("menu closed") << times(30, menu) + times(3, app) << false;
        QTest::newRow("focus came back") << times(3, menu) + times(1, own) << false;
        QTest::newRow("no menu came") << times(21, own) << false;
        QTest::newRow("app without a menu") << times(12, app) << false;
        QTest::newRow("a window opened") << times(1, window) << false;
        QTest::newRow("no window has the focus") << times(30, between) << true;
    }
    void theMenuOfAnIconKeepsThePopupOpen()
    {
        QFETCH(QList<TrayMenu::Desktop>, desktops);
        TrayMenu menu(nullptr);
        QSignalSpy changes(&menu, &TrayMenu::openChanged);
        menu.expect(4321);
        qint64 now = 0;
        for (const TrayMenu::Desktop &desktop : std::as_const(desktops))
            menu.look(desktop, now += 100);
        QTEST(menu.isOpen(), "open");
        QCOMPARE(changes.size(), menu.isOpen() ? 1 : 2);
    }

    void whatCountsAsAMenu()
    {
        const LONG popup = LONG(0x86000000), shell = LONG(0x96000000), normal = 0x14CF0000;
        QVERIFY(TrayMenu::isMenu(u"Qt5QWindowPopupDropShadowSaveBits"_s, popup));
        QVERIFY(!TrayMenu::isNormalWindow(u"Qt5QWindowPopupDropShadowSaveBits"_s, popup));
        QVERIFY(!TrayMenu::isMenu(u"Shell_TrayWnd"_s, shell) && TrayMenu::isNormalWindow(u"Shell_TrayWnd"_s, shell));
        QVERIFY(!TrayMenu::isMenu(u"Notepad"_s, normal) && TrayMenu::isNormalWindow(u"Notepad"_s, normal));
    }

private:
    // The file for the only screen
    static QString file()
    {
        const QScreen *screen = QGuiApplication::primaryScreen();
        const QString name = (screen->manufacturer() + screen->name() + screen->serialNumber()).toUpper();
        return paths::appData(u"services/systray/%1.json"_s.arg(QString(name).remove(QRegularExpression(uR"(\W)"_s))));
    }
    static void save(const QByteArray &text) { QVERIFY(testkit::write(file(), text)); }
    static QString saved(const QString &key)
    {
        const QJsonValue state = QJsonDocument::fromJson(testkit::read(file())).object()[key];
        return (state[u"is_pinned"_s].toBool() ? u"true "_s : u"false "_s)
               + QString::number(state[u"index"_s].toInt(-1));
    }

    testkit::Home m_home;
    std::unique_ptr<TrayIcons> m_tray;
};

YASB_TEST(TestSystray)
#include "tst_systray.moc"
