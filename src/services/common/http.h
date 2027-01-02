#pragma once

#include <QHttpHeaders>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <functional>
#include <stop_token>

class QThread;

namespace http {

struct Reply
{
    // The HTTP status, or 0 if there was no response
    int status = 0;
    QByteArray body;
    QHttpHeaders headers;
    // Empty on success
    QString error;
    bool timedOut = false;
};

// Uses the TLS implementation of Windows, which supports the same certificates as Edge. Otherwise Qt could load an
// OpenSSL library from another program in the PATH. Call this once after creating the application object.
void useWindowsTls();

// The thread that sends all requests. Qt looks up the system proxy on the calling thread, which can block for seconds
// on some networks.
QThread *thread();

// Sends a request with the User-Agent of YASB and calls done on the GUI thread. done is not called if owner has been
// destroyed.
void send(QObject *owner, const QByteArray &method, QNetworkRequest request, const QByteArray &body,
          std::function<void(const Reply &)> done);

// Blocks until the reply has finished, so it must not be used on the GUI thread. If received is set, it is called with
// the data as it arrives, and it can return false to cancel the request. Otherwise the reply contains all data at the
// end. Throws background::Cancelled if a stop is requested.
void waitFor(QNetworkReply &reply, const std::stop_token &stop = {},
             const std::function<bool(const QByteArray &)> &received = {});

// The HTTP status, or 0 if there was no response
int statusOf(const QNetworkReply &reply);

} // namespace http
