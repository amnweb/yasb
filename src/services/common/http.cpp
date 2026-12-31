#include "services/common/http.h"

#include "core/background.h"
#include "core/settings.h"

#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSslSocket>

void http::useWindowsTls()
{
    if (!QSslSocket::setActiveBackend(u"schannel"_s))
        qWarning() << "Qt has no support for the TLS of Windows";
}

QThread *http::thread()
{
    static QThread *const thread = background::startEventThread(u"Network"_s);
    return thread;
}

void http::send(QObject *owner, const QByteArray &method, QNetworkRequest request, const QByteArray &body,
                std::function<void(const Reply &)> done)
{
    static auto *const manager = [] {
        auto *created = new QNetworkAccessManager;
        created->moveToThread(thread());
        return created;
    }();
    if (!request.hasRawHeader("User-Agent"))
        request.setRawHeader("User-Agent", QByteArray("YASB/") + settings::VERSION);
    const auto answered = [owner = QPointer(owner), done = std::move(done)](QNetworkReply &reply) {
        const QNetworkReply::NetworkError error = reply.error();
        const Reply answer{
            .status = statusOf(reply),
            .body = reply.readAll(),
            .headers = reply.headers(),
            .error = error == QNetworkReply::NoError ? QString() : reply.errorString(),
            // Qt reports a transfer timeout as a canceled operation
            .timedOut = error == QNetworkReply::OperationCanceledError || error == QNetworkReply::TimeoutError,
        };
        background::post([owner, done, answer] {
            if (owner)
                done(answer);
        });
    };
    QMetaObject::invokeMethod(
        manager,
        [method, request, body, answered] {
            QNetworkReply *reply = manager->sendCustomRequest(request, method, body);
            QObject::connect(reply, &QNetworkReply::finished, reply, [reply, answered] {
                reply->deleteLater();
                answered(*reply);
            });
        },
        Qt::QueuedConnection);
}

void http::waitFor(QNetworkReply &reply, const std::stop_token &stop,
                   const std::function<bool(const QByteArray &)> &received)
{
    QEventLoop loop;
    bool ended = false;
    if (received) {
        const auto take = [&] {
            if (!ended && reply.bytesAvailable() > 0 && !received(reply.readAll())) {
                ended = true;
                loop.quit();
            }
        };
        QObject::connect(&reply, &QNetworkReply::readyRead, &loop, take);
        QObject::connect(&reply, &QNetworkReply::finished, &loop, take);
    }
    QObject::connect(&reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    {
        // Called on another thread. The destructor of the callback waits for it, so the event loop still exists here.
        const std::stop_callback stopped(
            stop, [&loop] { QMetaObject::invokeMethod(&loop, &QEventLoop::quit, Qt::QueuedConnection); });
        if (!reply.isFinished())
            loop.exec();
    }
    if (stop.stop_requested())
        throw background::Cancelled{};
}

int http::statusOf(const QNetworkReply &reply)
{
    return reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}
