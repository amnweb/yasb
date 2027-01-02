#pragma once

#include "win/windows.h"

#include <QString>

#include <mmdeviceapi.h>

// Names of audio devices. Both functions return an empty string on failure.
namespace audio {

// device may be null, for example on a PC without a microphone
QString deviceId(IMMDevice *device);
// For example Headphones (WH-1000XM4)
QString deviceName(IMMDevice *device);

} // namespace audio
