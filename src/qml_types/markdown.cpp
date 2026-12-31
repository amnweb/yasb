#include "qml_types/markdown.h"

#include "win/shell/shell.h"

#include <QColor>
#include <QImage>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocumentFragment>
#include <QTextList>
#include <QTextTable>
#include <QUrl>

namespace {

// Marks the frame of an alert and the paragraphs around it
constexpr int ALERT_BOX = QTextFormat::UserProperty;
constexpr std::array BULLETS{QTextListFormat::ListDisc, QTextListFormat::ListCircle, QTextListFormat::ListSquare};

struct AlertStyle
{
    QChar icon;
    // One of the colors passed from QML
    QString color;
    QString fill;
};

AlertStyle styleOf(const QString &kind)
{
    if (kind == u"tip")
        return {QChar(0xE930), u"success"_s, u"successFill"_s};
    if (kind == u"warning")
        return {QChar(0xE7BA), u"caution"_s, u"cautionFill"_s};
    if (kind == u"important")
        return {QChar(0xE946), u"caution"_s, u"cautionFill"_s};
    if (kind == u"caution")
        return {QChar(0xE783), u"critical"_s, u"criticalFill"_s};
    return {QChar(0xE946), u"accent"_s, u"infoFill"_s};
}

QColor colorIn(const QVariantMap &colors, const QString &name)
{
    return colors.value(name).value<QColor>();
}

int endOf(const QTextBlock &block)
{
    return block.position() + block.length() - 1;
}

int quoteLevel(const QTextBlock &block)
{
    return block.blockFormat().intProperty(QTextFormat::BlockQuoteLevel);
}

// A quote that starts with a marker such as [!NOTE]
struct Alert
{
    int start = 0;
    int end = 0;
    int markerLength = 0;
    // In lowercase
    QString kind;
};

QList<Alert> alertsIn(const QTextDocument *document)
{
    static const QRegularExpression marker(uR"(^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]\s*$)"_s,
                                           QRegularExpression::CaseInsensitiveOption);
    QList<Alert> alerts;
    bool isInside = false;
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        if (quoteLevel(block) == 0) {
            isInside = false;
            continue;
        }
        const QString word = block.text().section(u' ', 0, 0);
        if (const auto match = marker.match(word); match.hasMatch()) {
            alerts.append({block.position(), endOf(block), int(word.size()), match.captured(1).toLower()});
            isInside = true;
        } else if (isInside) {
            alerts.last().end = endOf(block);
        }
    }
    return alerts;
}

void insertBox(QTextCursor &cursor, const Alert &alert, const QVariantMap &colors)
{
    const AlertStyle style = styleOf(alert.kind);
    cursor.setPosition(std::min(alert.start + alert.markerLength + 1, alert.end));
    cursor.setPosition(alert.end, QTextCursor::KeepAnchor);
    const QTextDocumentFragment message = cursor.selection();
    cursor.setPosition(alert.start);
    cursor.setPosition(alert.end, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();

    // Qt needs a paragraph before and after a table
    QTextBlockFormat empty;
    empty.setLineHeight(0, QTextBlockFormat::FixedHeight);
    empty.setProperty(ALERT_BOX, true);
    cursor.setBlockFormat(empty);
    QTextTableFormat box;
    box.setBorder(0);
    box.setBackground(colorIn(colors, style.fill));
    box.setCellSpacing(0);
    box.setWidth(QTextLength(QTextLength::PercentageLength, 100));
    box.setProperty(ALERT_BOX, true);
    box.setColumnWidthConstraints(
        {QTextLength(QTextLength::FixedLength, 36), QTextLength(QTextLength::VariableLength, 0)});
    QTextTable *table = cursor.insertTable(1, 2, box);
    QTextCursor after = table->lastCursorPosition();
    after.movePosition(QTextCursor::NextBlock);
    QTextBlockFormat gap = empty;
    gap.setBottomMargin(8);
    after.setBlockFormat(gap);

    QTextTableCellFormat iconCell;
    iconCell.setPadding(12);
    // Icons are placed higher than text, so add some padding
    iconCell.setTopPadding(15);
    iconCell.setRightPadding(0);
    table->cellAt(0, 0).setFormat(iconCell);
    QTextTableCellFormat textCell;
    textCell.setPadding(12);
    textCell.setLeftPadding(0);
    table->cellAt(0, 1).setFormat(textCell);

    QTextCursor inside = table->cellAt(0, 0).firstCursorPosition();
    QTextBlockFormat unspaced;
    unspaced.setProperty(ALERT_BOX, true);
    inside.setBlockFormat(unspaced);
    QTextCharFormat icon;
    icon.setFontFamilies({u"Segoe Fluent Icons"_s});
    icon.setForeground(colorIn(colors, style.color));
    inside.insertText(style.icon, icon);

    inside = table->cellAt(0, 1).firstCursorPosition();
    inside.setBlockFormat({});
    QTextCharFormat title;
    title.setFontWeight(QFont::DemiBold);
    inside.insertText(alert.kind.at(0).toUpper() + alert.kind.sliced(1) + u"  "_s, title);
    inside.insertFragment(message);
    QTextBlockFormat unquoted;
    unquoted.setLeftMargin(0);
    unquoted.setRightMargin(0);
    unquoted.setProperty(QTextFormat::BlockQuoteLevel, 0);
    inside.setPosition(table->cellAt(0, 1).firstPosition());
    inside.setPosition(table->cellAt(0, 1).lastPosition(), QTextCursor::KeepAnchor);
    inside.mergeBlockFormat(unquoted);
}

void setSpacing(QTextCursor &cursor, const QTextBlock &block)
{
    cursor.setPosition(block.position());
    const QTextTable *table = cursor.currentTable();
    const bool isInOtherTable = table != nullptr && !table->format().boolProperty(ALERT_BOX);
    if (isInOtherTable || block.blockFormat().boolProperty(ALERT_BOX))
        return;
    QTextBlockFormat spacing;
    spacing.setTopMargin(block.blockFormat().headingLevel() > 0 && block.previous().isValid() ? 24 : 0);
    const bool isInList = block.textList() != nullptr && block.next().textList() != nullptr;
    spacing.setBottomMargin(isInList ? 4 : 12);
    if (table != nullptr && endOf(block) == table->lastPosition())
        spacing.setBottomMargin(0);
    if (const int level = quoteLevel(block); level > 0)
        spacing.setLeftMargin(20 * level);
    if (block.blockFormat().hasProperty(QTextFormat::BlockCodeFence))
        spacing.setNonBreakableLines(false);
    cursor.mergeBlockFormat(spacing);
}

void setFonts(QTextCursor &cursor, const QTextBlock &block, const QVariantMap &colors)
{
    const auto merge = [&cursor](int start, int end, const QTextCharFormat &format) {
        cursor.setPosition(start);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
        cursor.mergeCharFormat(format);
    };
    if (quoteLevel(block) > 0) {
        QTextCharFormat muted;
        muted.setForeground(colorIn(colors, u"quote"_s));
        merge(block.position(), endOf(block), muted);
    }
    if (const int level = block.blockFormat().headingLevel(); level > 0) {
        QTextCharFormat heading;
        // The first three levels are 18 px, the others 16 px
        if (level <= 3)
            heading.setFontPointSize(level < 3 ? 13.5 : 12);
        heading.setFontWeight(QFont::DemiBold);
        merge(block.position(), endOf(block), heading);
    }
    QTextCharFormat code;
    code.setFontFamilies({u"Consolas"_s});
    if (block.blockFormat().hasProperty(QTextFormat::BlockCodeFence)) {
        merge(block.position(), endOf(block), code);
        return;
    }
    // Collect them first, because changing the text ends the iteration
    QList<std::pair<int, int>> inlineCode;
    for (auto part = block.begin(); !part.atEnd(); ++part) {
        const QTextFragment fragment = part.fragment();
        if (fragment.charFormat().fontFixedPitch())
            inlineCode.append({fragment.position(), fragment.position() + fragment.length()});
    }
    for (const auto &[start, end] : std::as_const(inlineCode))
        merge(start, end, code);
}

// The bullet depends on the nesting level and not on the character in the source
void setBullets(const QTextBlock &block)
{
    QTextList *list = block.textList();
    if (list == nullptr || std::ranges::find(BULLETS, list->format().style()) == BULLETS.end())
        return;
    QTextListFormat format = list->format();
    format.setStyle(BULLETS[size_t(std::max(0, format.indent() - 1)) % BULLETS.size()]);
    list->setFormat(format);
}

QTextDocument *documentOf(QObject *holder)
{
    const auto *document = qobject_cast<QQuickTextDocument *>(holder);
    return document != nullptr ? document->textDocument() : nullptr;
}

} // namespace

void Markdown::show(QObject *holder, const QString &markdown, const QVariantMap &colors)
{
    if (QTextDocument *document = documentOf(holder)) {
        document->setMarkdown(markdown);
        style(document, colors);
    }
}

void Markdown::fitImages(QObject *holder, double width)
{
    if (QTextDocument *document = documentOf(holder))
        fitImages(document, width);
}

void Markdown::open(const QString &url)
{
    if (canOpen(url))
        win::shellOpen(url);
}

void Markdown::style(QTextDocument *document, const QVariantMap &colors)
{
    QTextCursor cursor(document);
    // Use a separate edit block, because Qt only knows the new tables after it has ended
    cursor.beginEditBlock();
    const QList<Alert> alerts = alertsIn(document);
    // Start with the last one, so that the positions of the others don't change
    for (auto alert = alerts.crbegin(); alert != alerts.crend(); ++alert)
        insertBox(cursor, *alert, colors);
    cursor.endEditBlock();

    document->setIndentWidth(20);
    // One edit block, so that Qt only updates the layout once
    cursor.beginEditBlock();
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        setSpacing(cursor, block);
        setFonts(cursor, block, colors);
        setBullets(block);
    }
    for (QTextFrame *frame : document->rootFrame()->childFrames()) {
        auto *table = qobject_cast<QTextTable *>(frame);
        if (table == nullptr || table->format().boolProperty(ALERT_BOX))
            continue;
        QTextTableFormat lines = table->format();
        lines.setBorder(1);
        lines.setBorderBrush(colorIn(colors, u"line"_s));
        lines.setBorderCollapse(true);
        lines.setCellPadding(6);
        lines.setCellSpacing(0);
        table->setFormat(lines);
    }
    cursor.endEditBlock();
}

void Markdown::fitImages(QTextDocument *document, double width)
{
    QTextCursor cursor(document);
    cursor.beginEditBlock();
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        QList<QTextFragment> images;
        for (auto part = block.begin(); !part.atEnd(); ++part) {
            if (part.fragment().charFormat().isImageFormat())
                images.append(part.fragment());
        }
        for (const QTextFragment &fragment : std::as_const(images)) {
            const QTextImageFormat image = fragment.charFormat().toImageFormat();
            const auto loaded = document->resource(QTextDocument::ImageResource, QUrl(image.name())).value<QImage>();
            if (loaded.isNull())
                continue;
            const double scale = width > 0 ? std::min(1.0, width / loaded.width()) : 1.0;
            const QSize size(qRound(loaded.width() * scale), qRound(loaded.height() * scale));
            if (size == QSize(qRound(image.width()), qRound(image.height())))
                continue;
            QTextImageFormat fitting;
            fitting.setWidth(size.width());
            fitting.setHeight(size.height());
            const int start = fragment.position();
            cursor.setPosition(start);
            cursor.setPosition(start + fragment.length(), QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(fitting);
        }
    }
    cursor.endEditBlock();
}

bool Markdown::canOpen(const QString &url)
{
    return QStringList{u"http"_s, u"https"_s, u"mailto"_s}.contains(QUrl(url).scheme());
}
