#pragma once

#include "win/windows.h"

#include <QString>

#include <optional>

// Connects headphones and other audio devices with classic Bluetooth. Windows only supports this through their audio
// driver. All functions block and must be called on a thread in a multithreaded COM apartment.
namespace bluetoothaudio {

// Whether the audio device is available. Returns nothing if there is no audio device with this name.
std::optional<bool> isConnected(const QString &name);

enum class Result { Done, NoAudio, Refused, Timeout, Stopped };
// Waits until the device is connected or disconnected, or until stop is set
Result setConnected(quint64 address, const QString &name, bool connected, HANDLE stop);

} // namespace bluetoothaudio
