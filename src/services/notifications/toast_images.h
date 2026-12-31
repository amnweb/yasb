#pragma once

#include <QString>

#include <functional>

// Resolves the images in the notifications of an app
struct ToastImages
{
    // Returns the package folder for ms-appx: URLs. Only called if it is needed. Empty if the app isn't packaged.
    std::function<QString()> package;
    // The local app data folder for ms-appdata:///local/ URLs. Empty if the app isn't packaged.
    QString data;
    // The folder with the images downloaded by Windows, and a function that returns the file name for a URL
    QString downloads;
    std::function<QString(const QString &url)> downloaded;

    static ToastImages ofApp(const QString &appId, const QString &family);

    // Returns the file for the source of an image, or an empty string if it doesn't exist on this PC. Nothing is
    // downloaded. Files on network shares are never opened, because their server would receive the credentials of the
    // user. All types of sources are listed at https://learn.microsoft.com/uwp/schemas/tiles/toastschema/element-image
    QString file(const QString &source) const;
};

// The install folder of a packaged app, or an empty string
QString packageFolder(const QString &appId);
