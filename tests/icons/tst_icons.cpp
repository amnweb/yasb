#include "icons/extract.h"
#include "icons/icon_provider.h"
#include "icons/icon_service.h"
#include "support/testing.h"

#include <QQuickImageProvider>

class TestIcons : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void iconUrlsCarryTheirSource()
    {
        const QString path = uR"(C:\Program Files\Ünï & co\a+b?.exe)"_s;
        for (const IconSource &source : {IconSource::file(path), IconSource::app(u"Family!App"_s),
                                         IconSource::window(0x1F2E3), IconSource::process(42)}) {
            const QString url = source.url(7);
            QVERIFY(url.startsWith(u"image://icon/"_s) && url.endsWith(u"/7"_s));
            QCOMPARE(url.count(u'/'), 5);
            QCOMPARE(IconSource::fromUrl(url.sliced(13)), source);
        }
        for (const QString &wrong : {u""_s, u"file"_s, u"window/x/0"_s, u"window/0/0"_s, u"other/1/0"_s, u"app//0"_s})
            QVERIFY(!IconSource::fromUrl(wrong));
        QCOMPARE(IconSource::file(u"C:\\a"_s).url(3), u"image://icon/file/Qzpc"
                                                      "YQ==/3"_s);
    }

    void aProgramsIconLoadsAndMakesQmlAskAgain()
    {
        IconProvider provider;
        const QString explorer = QDir::toNativeSeparators(qEnvironmentVariable("SystemRoot")) + u"\\explorer.exe"_s;
        const auto ask = [&](const IconSource &source, int width) {
            QSize size;
            return provider.requestImage(source.url(0).sliced(13), &size, QSize(width, width));
        };
        QSignalSpy changed(&IconService::instance(), &IconService::changed);
        const int revision = IconService::instance().revision();
        const QImage blank = ask(IconSource::file(explorer), 24);
        QCOMPARE(blank.size(), QSize(24, 24));
        QVERIFY(icons::drawnArea(blank).isEmpty());
        QVERIFY(changed.wait(testkit::LONGEST_WAIT));
        QVERIFY(IconService::instance().revision() > revision);
        const QImage icon = ask(IconSource::file(explorer), 24);
        QCOMPARE(icon.size(), QSize(24, 24));
        QVERIFY(icons::drawnArea(icon).width() > 16);
        // The icon isn't loaded again
        QTest::qWait(50);
        QCOMPARE(changed.size(), 1);

        // Icons from the shell have an alpha channel and aren't upside down
        const QImage folder = icons::fromShell(QDir::toNativeSeparators(qEnvironmentVariable("SystemRoot")), 48);
        QCOMPARE(folder.size(), QSize(48, 48));
        QCOMPARE(folder.pixelColor(0, 0).alpha(), 0);
        // The tab of a folder icon is at the top left
        const QRect area = icons::drawnArea(folder);
        QVERIFY(folder.pixelColor(area.left() + 8, area.top()).alpha() > 0);
        QCOMPARE(folder.pixelColor(area.right() - 8, area.top()).alpha(), 0);

        // Invalid icons return nothing
        QCOMPARE(ask({IconSource::Stock, 9999, {}}, 16).size(), QSize(16, 16));
    }

    void scalingKeepsColorsAndEdges()
    {
        QImage image(64, 64, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        for (int y = 16; y < 48; ++y) {
            for (int x = 16; x < 48; ++x)
                image.setPixelColor(x, y, QColor(200, 40, 90));
        }
        for (const int size : {16, 24, 100}) {
            const QImage scaled = icons::scaled(image, QSize(size, size));
            QCOMPARE(scaled.size(), QSize(size, size));
            const QColor middle = scaled.pixelColor(size / 2, size / 2);
            QVERIFY(qAbs(middle.red() - 200) < 14 && qAbs(middle.green() - 40) < 14 && middle.alpha() > 240);
            QCOMPARE(scaled.pixelColor(0, 0).alpha(), 0);
        }
        QCOMPARE(icons::drawnArea(image), QRect(16, 16, 32, 32));
    }
};

YASB_TEST(TestIcons)
#include "tst_icons.moc"
