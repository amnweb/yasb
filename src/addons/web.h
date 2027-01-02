#pragma once

#include "core/background.h"

namespace addons {

struct DownloadError : background::Failure
{
    // The HTTP status, or 0 if there was no response
    int status = 0;
};

// HTTP functions for addons. They block, so they are only used by yasbc and on background threads.
struct Web
{
    // Throws DownloadError
    std::function<QByteArray(const QString &url)> download;
    std::function<void(const QString &url, const QByteArray &json)> post;

    static Web internet();
};

} // namespace addons
