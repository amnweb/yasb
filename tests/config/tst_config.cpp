#include "support/testing.h"

#include "config/config.h"
#include "config/dotenv.h"

namespace {

QString alignName(const BarConfig &bar)
{
    switch (bar.align) {
    case BarConfig::Align::Start:
        return bar.vertical() ? u"top"_s : u"left"_s;
    case BarConfig::Align::Center:
        return u"center"_s;
    case BarConfig::Align::End:
        return bar.vertical() ? u"bottom"_s : u"right"_s;
    }
    return {};
}

QString autoHideName(BarConfig::AutoHide autoHide)
{
    switch (autoHide) {
    case BarConfig::AutoHide::Never:
        return u"never"_s;
    case BarConfig::AutoHide::Always:
        return u"always"_s;
    case BarConfig::AutoHide::Maximized:
        return u"maximized"_s;
    }
    return {};
}

QString animationName(BarAnimation::Type type)
{
    switch (type) {
    case BarAnimation::Type::None:
        return u"none"_s;
    case BarAnimation::Type::Slide:
        return u"slide"_s;
    case BarAnimation::Type::Fade:
        return u"fade"_s;
    }
    return {};
}

// Converts the config to the format of config_cases.json
QJsonObject dump(const YasbConfig &config)
{
    const auto text = [](const QString &value) { return value.isEmpty() ? QJsonValue() : QJsonValue(value); };
    QJsonObject bars;
    for (const auto &[name, bar] : config.bars) {
        QJsonObject widgets;
        for (const auto &[slot, names] : bar.widgets)
            widgets[slot] = QJsonArray::fromStringList(names);
        const QJsonValue length = bar.length.unit == BarLength::Unit::Auto ? QJsonValue(u"auto"_s)
                                  : bar.length.unit == BarLength::Unit::Percent
                                      ? QJsonValue(u"%1%"_s.arg(bar.length.value))
                                      : QJsonValue(bar.length.value);
        bars[name] = QJsonObject{
            {u"enabled"_s, bar.enabled},
            {u"layout"_s, text(bar.layout)},
            {u"theme"_s, text(bar.theme)},
            {u"screens"_s, QJsonArray::fromStringList(bar.screens)},
            {u"edge"_s, config::edgeName(bar.edge)},
            {u"align"_s, alignName(bar)},
            {u"length"_s, length},
            {u"thickness"_s, bar.thickness},
            {u"margin"_s, QJsonObject{{u"top"_s, bar.margin.top},
                                      {u"left"_s, bar.margin.left},
                                      {u"bottom"_s, bar.margin.bottom},
                                      {u"right"_s, bar.margin.right}}},
            {u"reserve_space"_s, bar.reserveSpace},
            {u"always_on_top"_s, bar.alwaysOnTop},
            {u"hide_on_fullscreen"_s, bar.hideOnFullscreen},
            {u"auto_hide"_s, autoHideName(bar.autoHide)},
            {u"backdrop"_s, bar.backdrop},
            {u"animation"_s,
             QJsonObject{{u"type"_s, animationName(bar.animation.type)}, {u"duration"_s, bar.animation.duration}}},
            {u"widgets"_s, widgets},
        };
    }
    return {{u"update_check"_s, config.updateCheck}, {u"theme"_s, text(config.theme)}, {u"bars"_s, bars}};
}

// Extracts the option paths from the nested YAML in the details
QStringList problemPaths(const QString &details)
{
    QStringList paths, open;
    for (const QString &line : details.split(u'\n', Qt::SkipEmptyParts)) {
        const qsizetype depth = std::ranges::find_if(line, [](QChar c) { return c != u' '; }) - line.begin();
        open = open.first(std::min(depth / 2, open.size()));
        const QString text = line.sliced(depth);
        if (text.startsWith(u"- "_s)) {
            if (!paths.contains(open.join(u'/')))
                paths.append(open.join(u'/'));
        } else {
            open.append(text.chopped(1));
        }
    }
    paths.sort();
    return paths;
}

ConfigError errorOf(const QByteArray &yaml)
{
    try {
        config::validate(YamlValue::parse(yaml));
    } catch (const ConfigError &error) {
        return error;
    }
    return {};
}

} // namespace

class TestConfig : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // config_cases.json contains the expected config or the positions of the errors for each case
    void testConfigCases_data()
    {
        QTest::addColumn<QByteArray>("yaml");
        QTest::addColumn<QJsonObject>("expected");
        const QJsonArray cases = QJsonDocument::fromJson(testkit::read(QStringLiteral(TEST_DATA "/config_cases.json")))
                                     .array();
        QVERIFY(cases.size() > 100);
        for (const QJsonValue &item : cases) {
            const QByteArray yaml = item[u"yaml"_s].toString().toUtf8();
            QTest::newRow(yaml.simplified().constData()) << yaml << item.toObject();
        }
    }

    void testConfigCases()
    {
        QFETCH(const QByteArray, yaml);
        QFETCH(const QJsonObject, expected);
        try {
            const QJsonObject got = dump(config::validate(YamlValue::parse(yaml)));
            QVERIFY2(expected.contains(u"config"_s), "This config should be refused");
            QCOMPARE(QJsonDocument(got).toJson(), QJsonDocument(expected[u"config"_s].toObject()).toJson());
        } catch (const ConfigError &error) {
            QStringList paths;
            for (const QJsonValue &path : expected[u"errors"_s].toArray()) {
                QStringList parts;
                for (const QJsonValue &part : path.toArray())
                    parts.append(part.toString());
                paths.append(parts.join(u'/'));
            }
            paths.sort();
            QCOMPARE(problemPaths(error.details), paths);
        }
    }

    void barsAndWidgetsKeepTheirOrder()
    {
        const YasbConfig config = config::validate(
            YamlValue::parse("bars:\n  z: {widgets: {right: [B, A], left: [C]}}\n  a: {}\n  m: {}\n"));
        QStringList names;
        for (const auto &[name, bar] : config.bars)
            names.append(name);
        QCOMPARE(names, (QStringList{u"z"_s, u"a"_s, u"m"_s}));
        QCOMPARE(config.bars[0].second.widgets.value(0).first, u"right"_s);
        QCOMPARE(config.bars[0].second.widgets.value(0).second, (QStringList{u"B"_s, u"A"_s}));
    }

    void problemsAreListedUnderTheirOption()
    {
        const ConfigError error = errorOf("bars:\n  top: {edge: up, thickness: -1}\ncolor: red\n");
        QCOMPARE(error.details, u"bars:\n"
                                u"  top:\n"
                                u"    edge:\n"
                                u"      - Input should be 'top', 'bottom', 'left' or 'right'\n"
                                u"    thickness:\n"
                                u"      - Input should be greater than or equal to 0\n"
                                u"color:\n"
                                u"  - Extra inputs are not permitted\n"_s);
    }

    void brokenYamlSaysWhere()
    {
        const testkit::Home home;
        home.config(u"config.yaml"_s, "bars:\n  top: {edge: top\n");
        try {
            config::read();
            QFAIL("It was read");
        } catch (const ConfigError &error) {
            QVERIFY2(error.message.contains(u"is not valid YAML"_s), qPrintable(error.message));
            QVERIFY2(error.details.startsWith(u"line "_s), qPrintable(error.details));
        }
    }

    void aliasesThatHoldThemselvesAreRefused()
    {
        QVERIFY_THROWS_EXCEPTION(YamlError, YamlValue::parse("a: &a [*a]\n"));
    }

    void aMissingConfigAndOneWithoutBarsCannotStart()
    {
        const testkit::Home home;
        QVERIFY_THROWS_EXCEPTION(ConfigError, config::load());
        home.config(u"config.yaml"_s, "bars: {}\n");
        QVERIFY_THROWS_EXCEPTION(ConfigError, config::load());
        QCOMPARE(config::read().bars.size(), 0);
    }

    void environmentVariablesAreFilledIn()
    {
        const testkit::Home home;
        qputenv("YASB_TEST_LAYOUT", "mine");
        home.config(u"config.yaml"_s,
                    "bars:\n  a: {layout: '$Env:YASB_TEST_LAYOUT-x', screens: ['$env:YASB_NOT_SET']}\n");
        const YasbConfig config = config::read();
        QCOMPARE(config.bar(u"a"_s)->layout, u"mine-x"_s);
        QCOMPARE(config.bar(u"a"_s)->screens, QStringList{QString()});
    }

    void dotenvReadsNamesQuotesAndComments()
    {
        const auto environment = [](const QString &name) { return name == u"HOME_DIR"_s ? u"/home"_s : QString(); };
        const auto variables = dotenv::parse(u"# comment\r\n"
                                             u"A=1\r\n"
                                             u"export B = two words # note\n"
                                             u"C='single # \\' $x'\n"
                                             u"D=\"line\\nbreak\"\n"
                                             u"E=${HOME_DIR}/${A}/${NOPE:-fallback}/${NOPE}\n"
                                             u"F=\n"
                                             u"G\n"
                                             u"H=a#b\n"_s,
                                             environment);
        const QList<std::pair<QString, QString>> expected = {
            {u"A"_s, u"1"_s},           {u"B"_s, u"two words"_s},         {u"C"_s, u"single # ' $x"_s},
            {u"D"_s, u"line\nbreak"_s}, {u"E"_s, u"/home/1/fallback/"_s}, {u"F"_s, u""_s},
            {u"H"_s, u"a#b"_s},
        };
        QCOMPARE(variables, expected);
    }

    void dotenvKeepsVariablesThatAreSet()
    {
        const testkit::Home home;
        qputenv("YASB_TEST_SET", "outer");
        home.config(u".env"_s, "YASB_TEST_SET=inner\nYASB_TEST_NEW=h\u00e9llo\n");
        dotenv::load();
        QCOMPARE(qEnvironmentVariable("YASB_TEST_SET"), u"outer"_s);
        QCOMPARE(qEnvironmentVariable("YASB_TEST_NEW"), u"h\u00e9llo"_s);
        QCOMPARE(dotenv::loadedNames(), QStringList{u"YASB_TEST_NEW"_s});
    }
};

YASB_TEST(TestConfig)
#include "tst_config.moc"
