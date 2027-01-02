#pragma once

#include <QHash>
#include <QQuickImageProvider>

// Provides the album art as image://media-art/<number>
class MediaArt : public QQuickImageProvider
{
public:
    MediaArt()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }

    // Sets all available images by their number
    static void keep(const QHash<int, QByteArray> &art);
    // Returns an empty string for 0
    static QString url(int number);

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
