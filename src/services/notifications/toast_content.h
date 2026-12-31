#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

#include <optional>

// The content of a notification from the XML of the app, see
// https://learn.microsoft.com/uwp/schemas/tiles/toastschema/schema-root
struct ToastContent
{
    // The same texts as in the notification list of Windows, without the attribution and empty texts
    QStringList texts;
    QString attribution;
    // The time set by the app. Can be empty.
    QDateTime time;
    // The arguments the app gets after a click, and the activation type: foreground, background or protocol
    QString launch;
    QString activation = u"foreground"_s;
    // The sources of the images, see toast_images.h
    QString logo;
    bool logoIsCircle = false;
    QString hero;
    QString image;

    // Returns nothing if the XML is invalid
    static std::optional<ToastContent> parse(const QString &xml);
};
