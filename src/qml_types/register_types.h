#pragma once

class QQmlEngine;

// Registers the QML module Yasb 1.0. contract/Yasb/plugins.qmltypes lists all of its types.
void registerQmlTypes();

// Registers the providers for image://icon, image://media-art and image://systray
void addImageProviders(QQmlEngine *engine);
