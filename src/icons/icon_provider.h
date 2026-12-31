#pragma once

#include <QQuickImageProvider>

// Provides image://icon/<window, process, app, file or stock>/<id>/<revision>
class IconProvider : public QQuickImageProvider
{
public:
    IconProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
