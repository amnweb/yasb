#include "core/text_format.h"
#include "support/testing.h"

class TestTextFormat : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testFormat_data()
    {
        QTest::addColumn<QString>("pattern");
        QTest::addColumn<QString>("text");
        QTest::newRow("nested") << u"{win[title]} - {win[process][name]}"_s << u"Notes - app.exe"_s;
        QTest::newRow("number") << u"{win[hwnd]} {win[hwnd]:x} {win[hwnd]:06d}"_s << u"255 ff 000255"_s;
        QTest::newRow("braces") << u"{{{win[title]}}}"_s << u"{Notes}"_s;
        QTest::newRow("width") << u"[{win[title]:>7}|{win[title]:*^9}|{win[title]:.3}]"_s
                               << u"[  Notes|**Notes**|Not]"_s;
        QTest::newRow("plain") << u"Desktop"_s << u"Desktop"_s;
        for (const QString &wrong : {u"{win[nope]}"_s, u"{win[title}"_s, u"{win[title]"_s, u"a } b"_s, u"{}"_s,
                                     u"{win[title][name]}"_s, u"{win[title]:d}"_s, u"{win.title}"_s})
            QTest::newRow(qPrintable(wrong)) << wrong << QString();
    }
    void testFormat()
    {
        QFETCH(QString, pattern);
        const QVariantMap window{
            {u"title"_s, u"Notes"_s}, {u"hwnd"_s, 255}, {u"process"_s, QVariantMap{{u"name"_s, u"app.exe"_s}}}};
        QTEST(text::format(pattern, {{u"win"_s, window}}).value_or(QString()), "text");
    }

    void testReplaceMatches()
    {
        const QString title = u"notes.txt - My Editor"_s;
        QCOMPARE(text::replaceMatches(title, u"(.+) - (.+)"_s, u"\\2: \\g<1>\\n"_s), u"My Editor: notes.txt\n"_s);
        QCOMPARE(text::replaceMatches(title, u"(?P<file>\\w+)\\.txt"_s, u"<\\g<file>>"_s), u"<notes> - My Editor"_s);
        QCOMPARE(text::replaceMatches(title, u"[aeo]"_s, u"_"_s), u"n_t_s.txt - My Edit_r"_s);
        QCOMPARE(text::replaceMatches(title, u"nothing"_s, u"x"_s), std::nullopt);
        // Every error is logged once
        testkit::expectLog(QtWarningMsg, u"Invalid regex pattern '\\(' or"_s);
        testkit::expectLog(QtWarningMsg, u"names a group"_s);
        for (int time = 0; time < 2; ++time) {
            QCOMPARE(text::replaceMatches(title, u"("_s, u"x"_s), std::nullopt);
            QCOMPARE(text::replaceMatches(title, u"o"_s, u"\\3"_s), std::nullopt);
        }
    }

    void testTitleAndSentenceCase()
    {
        QCOMPARE(text::titleCase(u"they're ON 2nd base"_s), u"They'Re On 2Nd Base"_s);
        QCOMPARE(text::sentenceCase(u"hELLO World"_s), u"Hello world"_s);
        QCOMPARE(text::sentenceCase({}), QString());
    }
};

YASB_TEST(TestTextFormat)
#include "tst_text_format.moc"
