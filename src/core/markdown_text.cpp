#include "core/markdown_text.h"

#include <QRegularExpression>

namespace {

QString stripped(QString text)
{
    // ![alt](url) and ![alt][name]
    static const QRegularExpression image(uR"(!\[[^\]]*\](?:\([^)]+\)|\[[^\]]*\]))"_s);
    // A tag has a letter, / or ! right after the <. So "x < 5" is treated as text and <https://yasb.dev> as a link.
    static const QRegularExpression tag(uR"(<(?!https?://[^>]+>)[A-Za-z/!][^>]*>)"_s);
    return text.remove(image).remove(tag);
}

// Replaces every match with the result of replacement
QString replaced(const QString &text, const QRegularExpression &pattern,
                 const std::function<QString(const QRegularExpressionMatch &)> &replacement)
{
    QString result;
    qsizetype end = 0;
    for (const QRegularExpressionMatch &match : pattern.globalMatch(text)) {
        result += QStringView(text).sliced(end, match.capturedStart() - end);
        result += replacement(match);
        end = match.capturedEnd();
    }
    return result + QStringView(text).sliced(end);
}

} // namespace

QString markdown::withoutImagesAndHtml(const QString &text)
{
    static const QRegularExpression code(uR"(^(`{3,}|~{3,}).*?(?:^\1[ \t]*$|\z)|``.+?``|`[^`\n]+`)"_s,
                                         QRegularExpression::MultilineOption
                                             | QRegularExpression::DotMatchesEverythingOption);
    QString result;
    qsizetype end = 0;
    for (const QRegularExpressionMatch &match : code.globalMatch(text)) {
        result += stripped(text.sliced(end, match.capturedStart() - end)) + match.captured();
        end = match.capturedEnd();
    }
    return (result + stripped(text.sliced(end))).trimmed();
}

QString markdown::withMarkdownImages(QString text)
{
    static const QRegularExpression image(u"<img\\s[^>]*/?>"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression source(uR"(src\s*=\s*["']([^"']+)["'])"_s);
    static const QRegularExpression alternative(uR"(alt\s*=\s*["']([^"']*)["'])"_s);
    return replaced(text, image, [](const QRegularExpressionMatch &tag) {
        const QRegularExpressionMatch url = source.match(tag.captured());
        return url.hasMatch() ? u"![%1](%2)"_s.arg(alternative.match(tag.captured()).captured(1), url.captured(1))
                              : tag.captured();
    });
}

QString markdown::withShortLinks(const QString &text, const QString &repository)
{
    static const QRegularExpression commit(
        uR"((?<![\[(])https://github\.com/[^/\s]+/[^/\s]+/commit/([0-9a-fA-F]{7,40})(?![0-9a-fA-F]))"_s);
    static const QRegularExpression pullRequest(uR"((?<![\[(])https://github\.com/[^/\s]+/[^/\s]+/pull/(\d+))"_s);
    static const QRegularExpression comparison(
        uR"((?<![<\[(])https://github\.com/[^/\s]+/[^/\s]+/compare/[^\s<>()]+)"_s);
    static const QRegularExpression commitAlone(uR"((?<![/\w])([0-9a-fA-F]{7,40})(?=[ \t\r]*$))"_s,
                                                QRegularExpression::MultilineOption);
    const auto link = [](const QString &name, const QString &url) { return u"[%1](%2)"_s.arg(name, url); };
    QString result = replaced(text, commit, [&](const QRegularExpressionMatch &match) {
        return link(match.captured(1).first(7), match.captured());
    });
    result = replaced(result, pullRequest, [&](const QRegularExpressionMatch &match) {
        return link(u'#' + match.captured(1), match.captured());
    });
    result = replaced(result, comparison,
                      [](const QRegularExpressionMatch &match) { return u"<%1>"_s.arg(match.captured()); });
    return replaced(result, commitAlone, [&](const QRegularExpressionMatch &match) {
        return link(match.captured(1).first(7), u"%1/commit/%2"_s.arg(repository, match.captured(1)));
    });
}
