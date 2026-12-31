// Tests the search with several providers and the data for QML

#include "bar/bar_manager.h"
#include "bar/bar_window.h"
#include "icons/icon_provider.h"
#include "services/quick_launch/launcher.h"

#include <QQmlEngine>

using testkit::Launcher;

namespace {

QVariantMap provider(const QString &prefix, QVariantMap options = {})
{
    options.insert({{u"enabled"_s, true}, {u"prefix"_s, prefix}});
    return options;
}

} // namespace

class TestQuickLaunch : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init() { testkit::failOnWarnings(); }

    void theIconsAreThere()
    {
        // Other tests load the icons of all rows. This is about icons that aren't visible there.
        static const QRegularExpression names(u"quickLaunchIcon\\(u\"([a-z-]+[a-z])\"_s\\)"_s);
        QDirListing files(QStringLiteral(YASB_REPOSITORY "/src/services/quick_launch"), {u"*.cpp"_s},
                          QDirListing::IteratorFlag::Recursive);
        int count = 0;
        for (const auto &file : files) {
            for (const auto &match : names.globalMatch(QString::fromUtf8(testkit::read(file.filePath())))) {
                const QString path = QUrl(quickLaunchIcon(match.captured(1))).toLocalFile();
                QVERIFY2(QFileInfo::exists(path), qPrintable(path));
                ++count;
            }
        }
        QVERIFY(count > 10);
        QVERIFY(imageUrl(u"<svg xmlns='http://www.w3.org/2000/svg'/>"_s).startsWith(u"data:image/svg+xml;base64,"_s));
        QCOMPARE(imageUrl(u"😀"_s), QString());
    }

    void aPrefixSearchesOneProvider()
    {
        Launcher launcher(QVariantMap{{u"calculator"_s, provider(u"="_s)}, {u"web_search"_s, provider(u"?"_s)}});
        QCOMPARE(launcher.search.prefixes().size(), 2);
        QCOMPARE(launcher.find(u"= 6*7"_s), QStringList{u"42"_s});
        QCOMPARE(launcher.column("provider"), QStringList{u"calculator"_s});
        QVERIFY(launcher.column("icon").first().endsWith(u"icons/calculator.svg"_s));
        QVERIFY(launcher.find(u"nothing for this"_s).isEmpty());
        QVERIFY(launcher.find(u"? cats"_s).contains(u"Search Google for \"cats\""_s));
    }

    void providersThatAreOffAreNotAsked()
    {
        Launcher launcher(QVariantMap{{u"calculator"_s, QVariantMap{{u"enabled"_s, false}, {u"prefix"_s, u"="_s}}},
                                      {u"unit_converter"_s, QVariantMap{{u"prefix"_s, u"~"_s}}},
                                      {u"color"_s, provider(u"c"_s)}});
        QCOMPARE(launcher.search.prefixes().size(), 1);
        QVERIFY(launcher.find(u"= 1+1"_s).isEmpty());
    }

    void theHomePageListsPrefixes()
    {
        Launcher launcher(QVariantMap{{u"calculator"_s, provider(u"="_s)}, {u"dev_tools"_s, provider(u"dev"_s)}});
        QSignalSpy queries(&launcher.search, &QuickLaunchSearch::queryRequested);
        launcher.search.setHomePage(true);
        QVERIFY(launcher.find({}).contains(u"="_s));
        QVERIFY(!launcher.pick(launcher.rowOf(u"="_s)));
        QCOMPARE(queries.takeFirst().first(), u"= "_s);
        // Selecting a tool of a provider types its name
        launcher.find(u"dev "_s);
        launcher.pick(launcher.rowOf(u"UUID Generator"_s));
        QCOMPARE(queries.takeFirst().first(), u"dev uuid "_s);
    }

    void theColourPickerIsAskedFor()
    {
        Launcher launcher(u"color"_s);
        QSignalSpy picks(&launcher.search, &QuickLaunchSearch::colorPickRequested);
        launcher.find(u"! "_s);
        launcher.pick(launcher.rowOf(u"Pick Color from Screen"_s));
        QCOMPARE(picks.takeFirst().first(), u"! "_s);
    }

    void onlyTheLastTextIsAnswered()
    {
        Launcher launcher(u"calculator"_s);
        QSignalSpy resets(launcher.search.results(), &QAbstractItemModel::modelReset);
        for (int i = 0; i < 50; ++i)
            launcher.search.search(u"! %1+1"_s.arg(i));
        QCOMPARE(launcher.wait(), QStringList{u"50"_s});
        QCOMPARE(resets.size(), 1);
    }

    void widgetsWithTheSameSettingsShareTheirProviders()
    {
        const QVariantMap settings{{u"calculator"_s, provider(u"="_s)}};
        const auto first = ProviderList::with(settings, 50), second = ProviderList::with(settings, 50);
        QCOMPARE(first, second);
        QVERIFY(ProviderList::with(settings, 10) != first);
        // Launchers with different settings don't share the providers
        Launcher one(u"calculator"_s), other(u"calculator"_s, {{u"priority"_s, 5}});
        QCOMPARE(one.find(u"! 1+1"_s), QStringList{u"2"_s});
        QCOMPARE(other.find(u"! 2+2"_s), QStringList{u"4"_s});
        QCOMPARE(one.column("title"), QStringList{u"2"_s});
    }

    void aRowThatIsGoneHasEmptyValues()
    {
        Launcher launcher(u"calculator"_s);
        ResultModel *model = launcher.search.results();
        for (const int role : model->roleNames().keys())
            QVERIFY(model->data(model->index(0), role).isValid());
        QVERIFY(!launcher.pick(5));
        QVERIFY(launcher.search.preview(5).isEmpty());
        QVERIFY(launcher.search.contextActions(-1).isEmpty());
    }

    void closingThePopupClearsIt()
    {
        Launcher launcher(u"calculator"_s);
        launcher.find(u"! 1+1"_s);
        launcher.search.deactivate();
        QVERIFY(launcher.column("title").isEmpty());
        launcher.search.search(u"! 2+2"_s);
        launcher.search.deactivate();
        Launcher::settle();
        QVERIFY(launcher.column("title").isEmpty());
        QVERIFY(!launcher.search.loading());
    }

    void aPreviewForQml()
    {
        SearchResult result{.title = u"file"_s, .provider = u"calculator"_s};
        result.preview = {.kind = Preview::Image,
                          .icon = quickLaunchIcon(u"file"_s),
                          .image = pngUrl("\x89PNG\r\n\x1a\n"),
                          .metadata = {{u"Size"_s, u"1 KB"_s}}};
        Launcher launcher(u"calculator"_s, {{u"show_preview"_s, false}});
        launcher.search.results()->setResults({result, {.title = u"none"_s}});
        const QVariantMap preview = launcher.search.preview(0);
        QCOMPARE(preview[u"kind"_s], u"image"_s);
        QVERIFY(preview[u"image_data"_s].toString().startsWith(u"data:image/png;base64,"_s));
        QCOMPARE(preview[u"metadata"_s].toStringList(), (QStringList{u"Size"_s, u"1 KB"_s}));
        QCOMPARE(preview[u"shown"_s], false);
        QVERIFY(launcher.search.preview(1).isEmpty());
    }

    void theWidgetSearches()
    {
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        addImageProviders(&engine);
        m_home.widget(u"test.Finder"_s, "import QtQuick\nimport Yasb.Widgets\nQuickLaunch { settings { homePage: true; "
                                        "calculator.enabled: true; webSearch { enabled: true; prefix: '??' } } }");
        BarManager manager(config::validate(YamlValue::parse("bars: {a: {widgets: {center: [test.Finder]}}}")),
                           &engine);
        manager.createBars();
        QQuickItem *widget = nullptr;
        QTRY_VERIFY((widget = testkit::findWidget(manager.bars().first()->contentItem(), u"Finder"_s)) != nullptr);
        auto *search = widget->findChild<QuickLaunchSearch *>();
        QVERIFY(search);
        const auto prefixes = [search] {
            QStringList all;
            for (const QVariant &prefix : search->prefixes())
                all.append(prefix.toMap()[u"prefix"_s].toString());
            return all;
        };
        QTRY_VERIFY(prefixes().contains(u"="_s) && prefixes().contains(u"??"_s));
        QVERIFY(!prefixes().contains(u"?"_s));
        QVERIFY(QMetaObject::invokeMethod(widget, "open"));
        QTRY_VERIFY(search->results()->rowCount() > 0);
        search->search(u"= 2+2"_s);
        QTRY_COMPARE(search->results()->rowCount(), 1);
        QCOMPARE(search->results()->result(0)->title, u"4"_s);
        QTest::qWait(50);
        QCOMPARE(testkit::takeAlerts(), QStringList());
    }

private:
    const testkit::Home m_home;
};

YASB_TEST(TestQuickLaunch)
#include "tst_quick_launch.moc"
