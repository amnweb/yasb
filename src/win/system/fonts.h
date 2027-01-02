#pragma once

class QObject;

namespace win {

// Loads fonts that are installed while YASB is running, until owner is destroyed
void followInstalledFonts(QObject *owner);

} // namespace win
