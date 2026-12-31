#include "support/testing.h"

#include "bar/bar_manager.h"
#include "bar/bar_window.h"
#include "services/wallpapers/thumbnail_cache.h"
#include "services/wallpapers/transition_effects.h"
#include "services/wallpapers/wallpaper_changer.h"
#include "services/wallpapers/wallpaper_files.h"
#include "services/wallpapers/wallpaper_layout.h"
#include "services/wallpapers/wallpaper_library.h"
#include "services/wallpapers/wallpaper_thumbnail.h"
#include "win/window/compositor.h"
#include "win/window/desktop.h"

#include <QImageWriter>
#include <QQuickWindow>
#include <QScreen>

#include <winrt/Windows.Foundation.Collections.h>

namespace {

const QRect RIGHT(1920, 0, 1920, 1080);
const QRect LEFT(0, 0, 1920, 1080);
const QString ON_RIGHT = u"monitor-0"_s;
const QString ON_LEFT = u"monitor-1"_s;

// Replaces the desktop of the user
class FakeDesktop : public DesktopWallpaper
{
public:
    QList<WallpaperMonitor> monitors() override { return screens; }
    QString shown(const QString &monitor) override { return own.value(monitor, everywhere); }
    bool set(const QString &monitor, const QString &path) override
    {
        if (refuses)
            return false;
        changes.append(monitor + u'>' + QFileInfo(path).fileName());
        if (monitor.isEmpty())
            everywhere = path;
        return true;
    }

    QList<WallpaperMonitor> screens{{ON_RIGHT, RIGHT}, {ON_LEFT, LEFT}};
    QString everywhere;
    // The wallpapers by monitor. If this isn't empty, the monitors have different ones.
    QHash<QString, QString> own;
    bool refuses = false;
    // Entries in the format monitor>file
    QStringList changes;
};

class FakeTransition : public WallpaperTransition
{
public:
    explicit FakeTransition(const TransitionRequest &request)
        : WallpaperTransition(request)
        , request(request)
    {
    }

    void start() override {}
    void end() { finish(); }

    const TransitionRequest request;
};

QImage plain(const QSize &size, const QColor &color)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(color);
    return image;
}

// Creates an image with rows in these colors from top to bottom
QImage striped(const QSize &size, const QList<QColor> &colors)
{
    QImage image(size, QImage::Format_RGB32);
    for (int y = 0; y < size.height(); ++y) {
        for (int x = 0; x < size.width(); ++x)
            image.setPixelColor(x, y, colors[y * colors.size() / size.height()]);
    }
    return image;
}

QStringList namesOf(const WallpaperLibrary &library)
{
    QStringList names;
    for (const QVariant &image : library.images())
        names.append(image.toMap()[u"name"_s].toString());
    return names;
}

bool draws(const winrt::Windows::UI::Composition::Visual &visual,
           const winrt::Windows::UI::Composition::CompositionBrush &brush)
{
    using namespace winrt::Windows::UI::Composition;
    if (const auto sprite = visual.try_as<SpriteVisual>()) {
        const auto mask = sprite.Brush().try_as<CompositionMaskBrush>();
        if (sprite.Brush() == brush || (mask && mask.Source() == brush))
            return true;
    }
    for (const auto &child : visual.as<ContainerVisual>().Children()) {
        if (draws(child, brush))
            return true;
    }
    return false;
}

} // namespace

class TestWallpapers : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        m_home = std::make_unique<testkit::Home>();
        m_folder = m_home->path(u"pictures"_s);
        QDir().mkpath(m_folder);
        // File Explorer doesn't sort numbers in names by their characters
        plain({160, 90}, Qt::red).save(file(u"wallpaper 1.png"_s));
        plain({160, 90}, Qt::green).save(file(u"wallpaper 2.png"_s));
        plain({160, 90}, Qt::blue).save(file(u"wallpaper 10.png"_s));
        m_desktop = std::make_unique<FakeDesktop>();
        m_desktop->everywhere = file(u"wallpaper 2.png"_s);
        DesktopWallpaper::setInstance(m_desktop.get());
        m_transitions.clear();
        m_changer = std::make_unique<WallpaperChanger>([this](const TransitionRequest &request) {
            m_transitions.append(new FakeTransition(request));
            return m_transitions.last();
        });
    }

    void cleanupTestCase() { win::shutdownCompositor(); }

    // Files

    void findsPicturesInFileExplorersOrder()
    {
        QDir().mkpath(file(u"a folder"_s));
        plain({4, 4}, Qt::red).save(file(u"a folder/PHOTO.JPG"_s), "JPG");
        testkit::write(file(u"notes.txt"_s), "x");
        QStringList names;
        // Pictures aren't listed twice if one folder is inside another one
        for (const QString &path : wallpaper_files::in({m_folder, file(u"a folder"_s), file(u"missing"_s)}))
            names.append(QDir(m_folder).relativeFilePath(QDir::fromNativeSeparators(path)));
        QCOMPARE(names, QStringList({u"a folder/PHOTO.JPG"_s, u"wallpaper 1.png"_s, u"wallpaper 2.png"_s,
                                     u"wallpaper 10.png"_s}));
    }

    void aThumbnailCoversTheSizeAndIsKept()
    {
        const QString picture = file(u"wallpaper 1.png"_s);
        QCOMPARE(thumbnail_cache::find(picture, {40, 40}), QString());
        const QString made = thumbnail_cache::make(picture, {40, 40});
        const QImage image(made);
        QCOMPARE(image.size(), QSize(40, 40));
        QCOMPARE(image.pixelColor(20, 20), QColor(Qt::red));
        QCOMPARE(thumbnail_cache::find(picture, {40, 40}), made);
        QCOMPARE(thumbnail_cache::make(file(u"missing.png"_s), {40, 40}), QString());
        QCOMPARE(thumbnail_cache::make(m_folder, {40, 40}), QString());
        // There are no temporary files left
        QCOMPARE(QDir(QFileInfo(made).path()).entryList(QDir::Files).size(), 1);
        // A modified picture gets a new thumbnail
        plain({10, 90}, Qt::yellow).save(picture);
        QCOMPARE(QImage(thumbnail_cache::make(picture, {40, 40})).pixelColor(20, 20), QColor(Qt::yellow));
    }

    void oldThumbnailsAreDeleted()
    {
        const QString kept = thumbnail_cache::make(file(u"wallpaper 1.png"_s), {40, 40});
        const QString old = thumbnail_cache::make(file(u"wallpaper 2.png"_s), {40, 40});
        QFile aged(old);
        QVERIFY(aged.open(QIODevice::ReadWrite));
        QVERIFY(aged.setFileTime(QDateTime::currentDateTime().addDays(-31), QFileDevice::FileModificationTime));
        aged.close();
        thumbnail_cache::prune();
        QVERIFY(QFileInfo::exists(kept));
        QVERIFY(!QFileInfo::exists(old));
    }

    void qmlGetsAThumbnailOnceItIsMade()
    {
        WallpaperThumbnail thumbnail;
        QSignalSpy sources(&thumbnail, &WallpaperThumbnail::sourceChanged);
        thumbnail.setProperty("path", file(u"wallpaper 10.png"_s));
        thumbnail.setProperty("size", QSize(32, 18));
        QTRY_VERIFY(!thumbnail.source().isEmpty());
        QCOMPARE(QImage(thumbnail.source().toLocalFile()).size(), QSize(32, 18));
        QCOMPARE(sources.size(), 1);
        thumbnail.setProperty("path", QString());
        QTRY_VERIFY(thumbnail.source().isEmpty());
    }

    // Layout

    void readsAPictureAsItsExifDataTurnsIt()
    {
        const QString path = file(u"turned.jpg"_s);
        QImageWriter writer(path);
        writer.setTransformation(QImageIOHandler::TransformationRotate90);
        QVERIFY(writer.write(plain({40, 20}, Qt::red)));
        QCOMPARE(wallpaper_layout::read(path).size(), QSize(20, 40));
        QCOMPARE(QImage(thumbnail_cache::make(path, {10, 20})).size(), QSize(10, 20));
    }

    void windowsMakesVeryLargePicturesSmaller()
    {
        const WallpaperSettings settings{.limits = WallpaperSettings::Limits{3840, 3840}};
        QCOMPARE(wallpaper_layout::copySize({3840, 2160}, settings), QSize(3840, 2160));
        QCOMPARE(wallpaper_layout::copySize({3900, 3860}, settings), QSize(3879, 3839));
        // The maximum size depends on the aspect ratio of the picture
        QCOMPARE(wallpaper_layout::copySize({7680, 1080}, settings), QSize(7680, 1080));
        QCOMPARE(wallpaper_layout::copySize({9000, 9000}, {}), QSize(9000, 9000));
    }

    void fillKeepsMoreOfTheTop()
    {
        // The picture is 50% higher than the screen, and a third of that is cut off at the top
        const QImage picture = striped({100, 150}, {Qt::red, Qt::green, Qt::blue});
        const QImage shown = wallpaper_layout::onMonitors(picture, {QRect(0, 0, 100, 75)}, {}).first();
        QCOMPARE(shown.size(), QSize(100, 75));
        QCOMPARE(shown.pixelColor(50, 24), QColor(Qt::red));
        QCOMPARE(shown.pixelColor(50, 25), QColor(Qt::green));
        QCOMPARE(shown.pixelColor(50, 74), QColor(Qt::green));
    }

    void whatAPictureDoesNotReachHasTheBackgroundColor_data()
    {
        QTest::addColumn<WallpaperFit>("fit");
        QTest::addColumn<bool>("reachesTheCorner");
        QTest::newRow("center") << WallpaperFit::Center << false;
        QTest::newRow("fit") << WallpaperFit::Fit << false;
        QTest::newRow("fill") << WallpaperFit::Fill << true;
        QTest::newRow("stretch") << WallpaperFit::Stretch << true;
        QTest::newRow("tile") << WallpaperFit::Tile << true;
        QTest::newRow("span") << WallpaperFit::Span << true;
    }

    void whatAPictureDoesNotReachHasTheBackgroundColor()
    {
        QFETCH(WallpaperFit, fit);
        QFETCH(bool, reachesTheCorner);
        const WallpaperSettings settings{.fit = fit, .background = Qt::cyan};
        const QImage shown = wallpaper_layout::onMonitors(plain({30, 30}, Qt::red), {QRect(0, 0, 200, 100)}, settings)
                                 .first();
        QCOMPARE(shown.pixelColor(100, 50), QColor(Qt::red));
        QCOMPARE(shown.pixelColor(0, 0), QColor(reachesTheCorner ? Qt::red : Qt::cyan));
    }

    void aWidePictureGoesAcrossMonitorsThatMakeOneScreen()
    {
        // The left half is red and the right half is blue
        QImage wide(400, 100, QImage::Format_RGB32);
        wide.fill(Qt::red);
        for (int y = 0; y < 100; ++y) {
            for (int x = 200; x < 400; ++x)
                wide.setPixelColor(x, y, Qt::blue);
        }
        const auto middles = [&](const QList<QRect> &monitors) {
            QList<QColor> colors;
            for (const QImage &image : wallpaper_layout::onMonitors(wide, monitors, {}))
                colors.append(image.pixelColor(image.width() / 4, image.height() / 2));
            return colors;
        };
        QCOMPARE(middles({{200, 0, 200, 100}, {0, 0, 200, 100}}), QList<QColor>({Qt::blue, Qt::red}));
        // If the monitors have an offset or different sizes, each one shows the picture separately
        QCOMPARE(middles({{200, 5, 200, 100}, {0, 0, 200, 100}}), QList<QColor>({Qt::red, Qt::red}));
        QCOMPARE(middles({{200, 0, 100, 100}, {0, 0, 200, 100}}), QList<QColor>({Qt::red, Qt::red}));
    }

    // Monitors and pictures of a transition

    void aTransitionPlaysWhereTheWallpaperChanges_data()
    {
        QTest::addColumn<WallpaperFit>("fit");
        QTest::addColumn<QRect>("monitor");
        QTest::addColumn<QList<QRect>>("areas");
        QTest::newRow("all") << WallpaperFit::Fill << QRect() << QList{RIGHT, LEFT};
        QTest::newRow("right") << WallpaperFit::Fill << RIGHT << QList{RIGHT};
        QTest::newRow("left") << WallpaperFit::Fill << LEFT << QList{LEFT};
        QTest::newRow("span all") << WallpaperFit::Span << QRect() << QList{RIGHT, LEFT};
        // A picture across all monitors can't be changed on a single one
        QTest::newRow("span left") << WallpaperFit::Span << LEFT << QList<QRect>();
        QTest::newRow("tile left") << WallpaperFit::Tile << LEFT << QList<QRect>();
    }

    void aTransitionPlaysWhereTheWallpaperChanges()
    {
        QFETCH(WallpaperFit, fit);
        QFETCH(QRect, monitor);
        const TransitionRequest request{.path = u"new.png"_s, .monitor = monitor, .shown = u"old.png"_s};
        QTEST(TransitionPlan::make(request, {RIGHT, LEFT}, fit).areas, "areas");
        // Monitors to the left of the primary one or above it have negative coordinates
        const QRect above(-1280, -300, 1280, 720);
        if (monitor.isNull())
            QCOMPARE(TransitionPlan::make(request, {LEFT, above}, fit).areas,
                     QList({QRect(1280, 300, 1920, 1080), QRect(0, 0, 1280, 720)}));
    }

    void eachMonitorStartsFromItsOwnWallpaper()
    {
        TransitionRequest request{
            .path = file(u"wallpaper 1.png"_s),
            .shownOnEach = {{LEFT, file(u"wallpaper 10.png"_s)}, {RIGHT, file(u"wallpaper 2.png"_s)}}};
        const auto before = [&](WallpaperFit fit) {
            QList<QColor> colors;
            for (const QImage &image : TransitionPlan::make(request, {RIGHT, LEFT}, fit).load({.fit = fit}).before)
                colors.append(image.pixelColor(960, 540));
            return colors;
        };
        QCOMPARE(before(WallpaperFit::Fill), QList<QColor>({Qt::green, Qt::blue}));
        // One of the files was deleted
        request.shownOnEach.last().second = file(u"deleted.png"_s);
        testkit::expectLog(QtWarningMsg, u"deleted.png.*without a transition"_s);
        QCOMPARE(before(WallpaperFit::Fill), QList<QColor>());
        // If one picture is shown across all monitors, only the copy of Windows contains the visible image
        QVERIFY(TransitionPlan::make(request, {RIGHT, LEFT}, WallpaperFit::Span)
                    .shown.first()
                    .endsWith(u"TranscodedWallpaper"_s));
    }

    void aDeletedWallpaperIsReadFromWindowsCopy()
    {
        TransitionRequest request{.path = file(u"wallpaper 1.png"_s), .shown = file(u"wallpaper 2.png"_s)};
        const auto shown = [&] { return TransitionPlan::make(request, {RIGHT, LEFT}, WallpaperFit::Fill).shown; };
        QCOMPARE(shown(), QStringList{request.shown});
        request.shown = file(u"deleted.png"_s);
        QVERIFY(shown().first().endsWith(u"TranscodedWallpaper"_s));
        // This copy only belongs to the first monitor
        request.monitor = LEFT;
        QCOMPARE(shown(), QStringList{request.shown});
    }

    void everyEffectBringsTheNewWallpaperInFrontOfTheOld_data()
    {
        QTest::addColumn<QString>("effect");
        for (const QString &name : transition_effects::names() + QStringList{u"unknown"_s})
            QTest::newRow(qPrintable(name)) << name;
    }

    void everyEffectBringsTheNewWallpaperInFrontOfTheOld()
    {
        QFETCH(QString, effect);
        const auto compositor = win::compositor();
        win::ImageSurfaces surfaces;
        for (const QSize size : {QSize(64, 32), QSize(32, 64), QSize(1920, 1080)}) {
            const auto surface = surfaces.create(plain(size, Qt::red));
            QCOMPARE(surface.Size().Width, float(size.width()));
            const auto monitor = compositor.CreateContainerVisual();
            const auto old = compositor.CreateSpriteVisual();
            old.Brush(compositor.CreateSurfaceBrush(surface));
            monitor.Children().InsertAtTop(old);
            const auto wallpaper = compositor.CreateSurfaceBrush(surfaces.create(plain(size, Qt::blue)));
            transition_effects::play(effect,
                                     {compositor, monitor, old, wallpaper, size, std::chrono::milliseconds(800)});
            bool isFirst = true, isShown = false;
            for (const auto &visual : monitor.Children()) {
                QVERIFY(!isFirst || visual == old);
                isShown = isShown || (!isFirst && draws(visual, wallpaper));
                isFirst = false;
            }
            QVERIFY(isShown);
        }
    }

    void theDocsListEveryEffect()
    {
        const QString docs = QString::fromUtf8(
            testkit::read(QString::fromUtf8(YASB_REPOSITORY "/docs/services/(Service)-Wallpapers.md")));
        const QString section = docs.section(u"#### transition : string"_s, 1, 1).section(u"Default:"_s, 0, 0);
        QStringList listed;
        for (const auto &match : QRegularExpression(u"`(\\w+)`"_s).globalMatch(section))
            listed.append(match.captured(1));
        listed.removeDuplicates();
        QStringList names = transition_effects::names();
        listed.sort();
        names.sort();
        QCOMPARE(listed, names);
    }

    // Setting the wallpaper

    void listsTheWallpapersAndFindsTheOneShown()
    {
        useRealScreen();
        WallpaperLibrary library(m_changer.get(), nullptr);
        scan(library);
        QCOMPARE(namesOf(library), QStringList({u"wallpaper 1"_s, u"wallpaper 2"_s, u"wallpaper 10"_s}));
        QCOMPARE(library.currentIndex(QGuiApplication::primaryScreen()->name()), 1);
        QCOMPARE(library.currentIndex(u"elsewhere"_s), -1);
    }

    void aTransitionPlaysBeforeTheWallpaperIsSet()
    {
        WallpaperLibrary library(m_changer.get(), nullptr);
        const QString first = file(u"wallpaper 1.png"_s), last = file(u"wallpaper 10.png"_s);
        QSignalSpy announced(&library, &WallpaperLibrary::wallpaperSet);
        QVERIFY(library.setWallpaper(first));
        QCOMPARE(m_desktop->changes, QStringList{u">wallpaper 1.png"_s});
        QCOMPARE(announced.size(), 1);

        library.setProperty("transition", u"circle"_s);
        QVERIFY(library.setWallpaper(last));
        QCOMPARE(m_transitions.size(), 1);
        const TransitionRequest &request = m_transitions.first()->request;
        QCOMPARE(request.effect, u"circle"_s);
        QCOMPARE(request.duration, 800);
        QCOMPARE(request.shown, first);
        QVERIFY(request.monitor.isNull() && request.shownOnEach.isEmpty());
        // No other wallpaper can be set during a transition
        QVERIFY(!library.setWallpaper(first));
        QVERIFY(!library.setWallpaperOn(first, 1));
        QCOMPARE(m_desktop->changes.size(), 1);
        QCOMPARE(announced.size(), 1);
        m_transitions.first()->end();
        QCOMPARE(m_desktop->changes.last(), u">wallpaper 10.png"_s);
        QCOMPARE(announced.last().first().toString(), last);

        // The next transition removes it from the desktop
        QSignalSpy closed(m_transitions.first(), &WallpaperTransition::closed);
        library.setProperty("transitionDuration", 1500);
        QVERIFY(library.setWallpaper(first));
        QCOMPARE(closed.size(), 1);
        QCOMPARE(m_transitions.last()->request.duration, 1500);
        m_transitions.last()->end();
        // Without a duration, there is no transition
        library.setProperty("transitionDuration", 0);
        QVERIFY(library.setWallpaper(last));
        QCOMPARE(m_transitions.size(), 2);
        QCOMPARE(m_desktop->changes.last(), u">wallpaper 10.png"_s);
    }

    void oneScreenGetsAWallpaper()
    {
        WallpaperLibrary library(m_changer.get(), nullptr);
        library.setProperty("transition", u"circle"_s);
        m_desktop->own[ON_LEFT] = file(u"wallpaper 10.png"_s);
        QCOMPARE(library.screenCount(), 2);
        QVERIFY(!library.setWallpaperOn(file(u"wallpaper 1.png"_s), 2));
        QVERIFY(!library.setWallpaperOn(file(u"wallpaper 1.png"_s), -1));
        QVERIFY(library.setWallpaperOn(file(u"wallpaper 1.png"_s), 1));
        QCOMPARE(m_transitions.last()->request.monitor, LEFT);
        QCOMPARE(m_transitions.last()->request.shown, file(u"wallpaper 10.png"_s));
        m_transitions.last()->end();
        QCOMPARE(m_desktop->changes, QStringList{ON_LEFT + u">wallpaper 1.png"_s});
    }

    void screensWithDifferentWallpapersAreAllAskedFor()
    {
        WallpaperLibrary library(m_changer.get(), nullptr);
        library.setProperty("transition", u"circle"_s);
        m_desktop->everywhere.clear();
        m_desktop->own = {{ON_RIGHT, u"a.png"_s}, {ON_LEFT, u"b.png"_s}};
        library.setWallpaper(file(u"wallpaper 1.png"_s));
        QVERIFY(m_transitions.first()->request.shownOnEach
                == (QList<std::pair<QRect, QString>>{{RIGHT, u"a.png"_s}, {LEFT, u"b.png"_s}}));
    }

    void aWallpaperWindowsRefusesIsNotAnnounced()
    {
        WallpaperLibrary library(m_changer.get(), nullptr);
        QSignalSpy announced(&library, &WallpaperLibrary::wallpaperSet);
        m_desktop->refuses = true;
        QVERIFY(!library.setWallpaper(file(u"wallpaper 1.png"_s)));
        library.setProperty("transition", u"circle"_s);
        QVERIFY(library.setWallpaper(file(u"wallpaper 1.png"_s)));
        QSignalSpy closed(m_transitions.first(), &WallpaperTransition::closed);
        m_transitions.first()->end();
        // Windows would never destroy its window
        QCOMPARE(closed.size(), 1);
        QVERIFY(!m_changer->isPlaying());
        QCOMPARE(announced.size(), 0);
    }

    void aLibraryThatIsGoneIsNotTold()
    {
        auto library = std::make_unique<WallpaperLibrary>(m_changer.get(), nullptr);
        library->setProperty("folders", QStringList{m_folder});
        library->setProperty("transition", u"circle"_s);
        library->refresh();
        library->setWallpaper(file(u"wallpaper 1.png"_s));
        library.reset();
        m_transitions.first()->end();
        QCOMPARE(m_desktop->changes.size(), 1);
        QTest::qWait(50);
    }

    void aRandomWallpaperIsNeverTheLastOne()
    {
        WallpaperLibrary library(m_changer.get(), nullptr);
        library.setProperty("folders", QStringList{m_folder});
        for (int pick = 1; pick <= 8; ++pick) {
            library.setRandomWallpaper();
            QTRY_COMPARE(m_desktop->changes.size(), pick);
        }
        for (qsizetype pick = 1; pick < m_desktop->changes.size(); ++pick)
            QVERIFY(m_desktop->changes[pick] != m_desktop->changes[pick - 1]);
    }

    void aChangeOutsideYasbIsNoticed()
    {
        useRealScreen();
        WallpaperLibrary library(m_changer.get(), nullptr);
        scan(library);
        QSignalSpy currentChanged(&library, &WallpaperLibrary::currentChanged);
        m_desktop->everywhere = file(u"wallpaper 1.png"_s);
        scan(library);
        QCOMPARE(currentChanged.size(), 1);
        QCOMPARE(library.currentIndex(QGuiApplication::primaryScreen()->name()), 0);
    }

    // The widget

    void theGalleryOpensOnTheWallpaperShownAndSetsAnother()
    {
        testkit::failOnWarnings();
        useRealScreen();
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        BarManager bars(config::validate(YamlValue::parse("bars: {a: {widgets: {center: [Wallpapers]}}}")), &engine);
        bars.createBars();
        QQuickItem *widget = nullptr;
        QTRY_VERIFY((widget = testkit::findWidget(bars.bars().first()->contentItem(), u"Wallpapers"_s)) != nullptr);
        QObject *settings = widget->property("settings").value<QObject *>();
        settings->setProperty("folders", QStringList{m_folder});
        settings->setProperty("animationDuration", 10);
        const auto gallery = [widget] { return widget->property("opened").value<QQuickWindow *>(); };
        QVERIFY(QMetaObject::invokeMethod(widget, "toggleGallery", QString()));
        QVERIFY(gallery() != nullptr);
        QQuickItem *view = testkit::named(gallery()->contentItem(), u"wallpapers"_s);
        QVERIFY(view != nullptr);
        QTRY_COMPARE(view->property("count").toInt(), 3);
        QTRY_VERIFY(gallery()->property("sliding").toBool());
        QCOMPARE(view->property("selected").toInt(), 1);
        QTest::keyClick(gallery(), Qt::Key_End);
        QCOMPARE(view->property("selected").toInt(), 2);
        // After the last image comes the first one
        QTest::keyClick(gallery(), Qt::Key_Right);
        QCOMPARE(view->property("selected").toInt(), 0);
        QTest::keyClick(gallery(), Qt::Key_Left);
        QTest::keyClick(gallery(), Qt::Key_Return);
        QCOMPARE(m_desktop->changes, QStringList{u">wallpaper 10.png"_s});
        QTRY_VERIFY(gallery() == nullptr);
    }

private:
    QString file(const QString &name) const { return QDir::toNativeSeparators(m_folder + u'/' + name); }

    // Uses the monitor of the test's screen
    void useRealScreen()
    {
        MONITORINFO info{.cbSize = sizeof info};
        QVERIFY(GetMonitorInfoW(win::monitorOf(QGuiApplication::primaryScreen()), &info));
        const RECT &area = info.rcMonitor;
        m_desktop->screens = {{ON_LEFT, QRect(area.left, area.top, area.right - area.left, area.bottom - area.top)}};
    }

    void scan(WallpaperLibrary &library) const
    {
        library.setProperty("folders", QStringList{m_folder});
        library.refresh();
        QVERIFY(library.scanning());
        QTRY_VERIFY(!library.scanning());
    }

    std::unique_ptr<testkit::Home> m_home;
    QString m_folder;
    std::unique_ptr<FakeDesktop> m_desktop;
    std::unique_ptr<WallpaperChanger> m_changer;
    QList<FakeTransition *> m_transitions;
};

YASB_TEST(TestWallpapers)
#include "tst_wallpapers.moc"
