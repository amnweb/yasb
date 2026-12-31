#pragma once

#include "icons/icon_source.h"

#include <QList>
#include <QString>
#include <QVariantMap>

#include <optional>

// An item in the context menu of a result
struct MenuAction
{
    QString id;
    QString label;
    bool enabled = true;
    bool separatorBefore = false;
};

// The preview for the selected result: a text, an image or a form
struct Preview
{
    struct Field
    {
        QString id;
        // text or multiline
        QString type;
        QString label;
        QString placeholder;
        QString value;
    };

    enum Kind { None, Text, Image, Edit };

    Kind kind = None;
    QString text;
    // The URL of an image that is shown instead of the text
    QString icon;
    QString image;
    QString title;
    QString subtitle;
    // Pairs of label and value
    QList<std::pair<QString, QString>> metadata;
    // The fields of a form. Its button calls submit() with action.
    QList<Field> fields;
    QString action;

    // The data for Preview.qml. Empty if there is no preview.
    QVariantMap toMap() const;
};

// A search result
struct SearchResult
{
    QString title;
    QString description;
    // The URL of an image. Empty if the icon comes from an app, file or window, or if a text such as an emoji is used.
    QString icon;
    std::optional<IconSource> iconSource;
    QString iconText;
    // A file or folder that can be dragged from the popup
    QString path;
    // The ID of the provider
    QString provider;
    // Data the provider needs to run the result
    QVariantMap data;
    // If this is set, selecting the result types this text after the prefix
    std::optional<QString> query;
    // Selecting the result starts the color picker
    bool picksColor = false;
    // A heading that can't be selected
    bool isSeparator = false;
    // The provider is still loading and repeats the search when it has finished
    bool isLoading = false;
    QList<MenuAction> actions = {};
    Preview preview = {};
};

// Converts SVG text or image data to a URL
QString svgUrl(const QString &svg);
QString pngUrl(const QByteArray &png);
// Returns the URL for a custom icon, which can be SVG text or the path of a file. Empty if it is neither.
QString imageUrl(const QString &icon);
// Returns the URL of an icon in Widgets/QuickLaunch/icons. name doesn't include .svg.
QString quickLaunchIcon(const QString &name);
