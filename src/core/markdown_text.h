#pragma once

#include <QString>

// Prepares Markdown before it is displayed
namespace markdown {

// Removes images and HTML tags, so that displaying the text doesn't load anything from the internet. Code blocks are
// not changed.
QString withoutImagesAndHtml(const QString &text);

// Converts HTML images to Markdown images
QString withMarkdownImages(QString text);
// Shortens links to commits, pull requests and comparisons on GitHub. A commit hash at the end of a line is linked to
// the commit in repository, for example https://github.com/amnweb/yasb.
QString withShortLinks(const QString &text, const QString &repository);

} // namespace markdown
