#pragma once

#include <QByteArray>
#include <QString>

#include <stop_token>

// The format of .ysb files, the encrypted backups of YASB Cloud, which only the user's key opens. Changing it needs a
// new version number, and files with an earlier number still have to open:
//
//     8   magic, "YASBSNAP"
//     2   version of the format, little-endian as all sizes here
//     2   zero
//     4   size of the header
//     ... header, JSON with the sizes of what follows
//     60  the key of this file, encrypted with the user's: nonce 12, key 32, tag 16
//     ... frames: the size in 4 bytes, the encrypted data and its tag of 16
//
// It is AES-256-GCM. The nonce of a frame is a prefix of 7 bytes, its number in 4 bytes, big-endian, and 1 for the last
// one. The SHA-256 of the header and the number are authenticated with it, so no frame can be changed, moved or left out.
namespace cloud {

struct Encrypted
{
    qint64 size = 0;
    // Hash of the whole .ysb file. The server verifies it.
    QString sha256;
};

// Both functions only keep one frame in memory. If they fail, destination is deleted. They throw background::Failure,
// or background::Cancelled if a stop is requested.
Encrypted encryptFile(const QString &source, const QString &destination, const QByteArray &key,
                      const std::stop_token &stop = {}, qint64 frameSize = 1024 * 1024);
void decryptFile(const QString &source, const QString &destination, const QByteArray &key,
                 const std::stop_token &stop = {});

} // namespace cloud
