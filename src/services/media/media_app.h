#pragma once

#include "services/media/media_player.h"

// Finds the app of a media session. Sessions are identified by an App User Model ID, or sometimes by the name of the
// program. This calls the shell and other programs, so don't use it on the GUI thread. Needs COM.
MediaApp mediaApp(const QString &id);

// Activates the window of the app. If no window has its ID, a window of its process is used.
void openMediaApp(const MediaApp &app);
