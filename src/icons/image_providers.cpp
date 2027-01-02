#include "icons/image_providers.h"

#include "icons/icon_provider.h"
#include "icons/icon_service.h"
#include "services/media/media_art.h"
#include "services/systray/tray_icons.h"

#include <QQmlEngine>

void addImageProviders(QQmlEngine *engine)
{
    engine->addImageProvider(u"icon"_s, new IconProvider);
    // Create this on the GUI thread, because the provider can be called on other threads
    IconService::instance();
    engine->addImageProvider(u"systray"_s, new TrayIconProvider);
    engine->addImageProvider(u"media-art"_s, new MediaArt);
}
