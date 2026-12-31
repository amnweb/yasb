#pragma once

#include "win/windows.h"

#include <QObject>

#include <functional>
#include <optional>

namespace win {

// If it returns a value, this is the result of the message
using MessageHandler = std::function<std::optional<LRESULT>(HWND, WPARAM, LPARAM)>;

// Calls handler for every message of this type that is sent to a Qt window of YASB, until owner is destroyed. YASB only
// has this one native event filter, so add handlers here instead of installing another one.
//
// Qt calls native filters twice for posted messages: in the event loop and in the window procedure. The handler is
// called twice as well. A message that Windows sends to all windows, for example TaskbarCreated, arrives once for every
// window of YASB. Start a timer in the handler to combine these calls.
void onMessage(UINT message, QObject *owner, MessageHandler handler);

} // namespace win
