#include "support/testing.h"

#include "qml_types/markdown.h"

#include <QTextBlock>
#include <QTextTable>

class TestMarkdown : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void imagesShrinkToTheTextWidth()
    {
        QTextDocument document;
        document.setMarkdown(u"![wide](wide.png) ![small](small.png) ![gone](missing.png)"_s);
        // Added after the text, in the same order as in a TextEdit
        document.addResource(QTextDocument::ImageResource, QUrl(u"wide.png"_s),
                             QImage(1600, 100, QImage::Format_ARGB32));
        document.addResource(QTextDocument::ImageResource, QUrl(u"small.png"_s), QImage(40, 20, QImage::Format_ARGB32));
        const auto sizes = [&document] {
            QList<QSizeF> sizes;
            for (auto part = document.begin().begin(); !part.atEnd(); ++part) {
                const QTextImageFormat image = part.fragment().charFormat().toImageFormat();
                if (image.isValid())
                    sizes.append({image.width(), image.height()});
            }
            return sizes.first(2);
        };
        Markdown::fitImages(&document, 800);
        QCOMPARE(sizes(), (QList<QSizeF>{{800, 50}, {40, 20}}));
        Markdown::fitImages(&document, 400);
        QCOMPARE(sizes(), (QList<QSizeF>{{400, 25}, {40, 20}}));
    }

    void anAlertBecomesABox()
    {
        QTextDocument document;
        document.setMarkdown(
            u"Before\n\n> [!WARNING]\n> Careful **now**\n>\n> And here\n\nBetween\n\n> Only a quote\n\n"
            "| a | b |\n|---|---|\n| 1 | 2 |\n"_s);
        Markdown::style(&document, {{u"cautionFill"_s, QColor(Qt::red)},
                                    {u"caution"_s, QColor(Qt::yellow)},
                                    {u"quote"_s, QColor(Qt::gray)},
                                    {u"line"_s, QColor(Qt::blue)}});
        QList<QTextTable *> tables;
        for (QTextFrame *frame : document.rootFrame()->childFrames())
            tables.append(qobject_cast<QTextTable *>(frame));
        QCOMPARE(tables.size(), 2);
        QCOMPARE(tables[0]->format().background().color(), QColor(Qt::red));
        QTextCursor text = tables[0]->cellAt(0, 1).firstCursorPosition();
        QCOMPARE(text.block().text(), u"Warning  Careful now"_s);
        QCOMPARE(text.block().next().text(), u"And here"_s);
        QCOMPARE(text.block().blockFormat().intProperty(QTextFormat::BlockQuoteLevel), 0);
        const QTextCursor icon = tables[0]->cellAt(0, 0).lastCursorPosition();
        QCOMPARE(icon.charFormat().foreground().color(), QColor(Qt::yellow));
        // Tables from the text of the user have borders
        QCOMPARE(tables[1]->format().borderBrush().color(), QColor(Qt::blue));
        const QTextBlock quote = document.find(u"Only a quote"_s).block();
        QCOMPARE(quote.blockFormat().intProperty(QTextFormat::BlockQuoteLevel), 1);
        QCOMPARE(quote.begin().fragment().charFormat().foreground().color(), QColor(Qt::gray));
    }

    void anAlertWithoutTextIsNoProblem()
    {
        QTextDocument document;
        document.setMarkdown(u"> [!TIP]"_s);
        Markdown::style(&document, {});
        QVERIFY(document.toPlainText().contains(u"Tip"_s));
    }

    void opensOnlyWebPagesAndMail_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<bool>("opens");
        QTest::newRow("web") << u"https://yasb.dev"_s << true;
        QTest::newRow("upper case") << u"HTTP://yasb.dev"_s << true;
        QTest::newRow("mail") << u"mailto:a@b.c"_s << true;
        QTest::newRow("file") << u"file:///C:/Windows/System32/calc.exe"_s << false;
        QTest::newRow("path") << uR"(C:\Windows\System32\calc.exe)"_s << false;
        QTest::newRow("program") << u"calc.exe"_s << false;
        QTest::newRow("settings") << u"ms-settings:display"_s << false;
    }

    void opensOnlyWebPagesAndMail()
    {
        QFETCH(QString, url);
        QTEST(Markdown::canOpen(url), "opens");
    }

    void theViewShowsIt()
    {
        testkit::failOnWarnings();
        QQmlEngine engine;
        engine.addImportPath(paths::qmlDir());
        QQmlComponent component(&engine);
        component.setData("import Yasb.Common\nMarkdownView { width: 300; markdown: '# Title\\n\\nText' }", {});
        const std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));
        QString text;
        QVERIFY(QMetaObject::invokeMethod(view.get(), "getText", qReturnArg(text), 0, 100));
        QCOMPARE(text, u"Title\nText"_s);
    }
};

YASB_TEST(TestMarkdown)
#include "tst_markdown.moc"
