#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

class QTextDocument;

// Shows Markdown in a TextEdit, with a style similar to GitHub. Used by MarkdownView.qml.
class Markdown : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    // holder is the textDocument of a TextEdit. colors contains line, quote, accent, success, caution and critical, and
    // the backgrounds of the alerts: infoFill, successFill, cautionFill and criticalFill.
    Q_INVOKABLE void show(QObject *holder, const QString &markdown, const QVariantMap &colors);
    // Shrinks images that are wider than width. Images are loaded after the text.
    Q_INVOKABLE void fitImages(QObject *holder, double width);
    // Only opens web pages and email addresses
    Q_INVOKABLE void open(const QString &url);

    static void style(QTextDocument *document, const QVariantMap &colors);
    static void fitImages(QTextDocument *document, double width);
    // The text can come from anyone, and a file: link could start a program
    static bool canOpen(const QString &url);
};
