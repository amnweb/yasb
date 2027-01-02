#pragma once

class QQmlEngine;

// Registers the providers for image://icon, image://media-art and image://systray
void addImageProviders(QQmlEngine *engine);
