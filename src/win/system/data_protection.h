#pragma once

#include <QByteArray>

namespace win {

// Encrypts data for the current Windows user. It can only be decrypted by this user with the same purpose. Returns an
// empty array on failure.
QByteArray protectData(const QByteArray &data, const QByteArray &purpose);
QByteArray unprotectData(const QByteArray &data, const QByteArray &purpose);

} // namespace win
