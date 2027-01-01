#pragma once

#include "cloud/outside.h"
#include "support/fake_bar.h"
#include "support/fake_http.h"
#include "support/testing.h"

#include <QCryptographicHash>
#include <QJsonArray>

namespace testkit {

// A fake server for YASB Cloud with a single account
class FakeCloud
{
public:
    struct Stored
    {
        QJsonObject data;
        QByteArray content;
    };

    FakeCloud()
        : m_http([this](const HttpRequest &request) { return answer(request); })
    {
    }

    cloud::Outside outside()
    {
        return {.server = {m_http.url(), patience, std::chrono::milliseconds(20)},
                .bar = bar.process(),
                // Called on a background thread
                .setSchedule =
                    [this](bool on) {
                        // Both in one step, because a test sets the failure for the next call as soon as it sees this
                        // one
                        const QString failure = background::ask([&] {
                            scheduled.append(on);
                            return scheduleFailure;
                        });
                        if (!failure.isEmpty())
                            throw background::Failure{failure};
                    },
                .showToast = [this](const win::Toast &toast) { toasts.append(toast); },
                .open = [this](const QString &target) { opened.append(target); }};
    }

    // Simulates that the user is already signed in
    static void signIn(const QString &token = u"token"_s) { cloud::Session().signIn(signInAnswer(token)); }

    static QJsonObject signInAnswer(const QString &token = u"token"_s)
    {
        return {{u"access_token"_s, token},
                {u"device_token"_s, u"device"_s},
                {u"user"_s, QJsonObject{{u"id"_s, u"u1"_s}, {u"email"_s, u"e@example.com"_s}}},
                {u"master_key"_s, QString::fromLatin1(QByteArray(32, 'k').toBase64())}};
    }

    // Adds the newest backup
    void add(const QString &id, const QString &note, const QByteArray &content = {})
    {
        backups.prepend({QJsonObject{{u"id"_s, id},
                                     {u"note"_s, note},
                                     {u"size_bytes"_s, 1536},
                                     {u"device_name"_s, u"PC"_s},
                                     {u"app_version"_s, u"3.0.0"_s},
                                     {u"created_at"_s, u"2026-08-01T10:20:30Z"_s}},
                         content});
    }

    // Returns the requests since the last call, for example "GET /me"
    QStringList takeRequests()
    {
        QStringList all;
        for (const HttpRequest &request : std::exchange(m_http.requests, {})) {
            all.append(request.method + u' ' + request.path().sliced(3)
                       + (request.url.hasQuery() ? u'?' + request.url.query() : QString()));
        }
        return all;
    }

    QJsonObject account{
        {u"user"_s, QJsonObject{{u"id"_s, u"u1"_s}, {u"email"_s, u"e@example.com"_s}}},
        {u"subscription"_s, QJsonObject{{u"plan_id"_s, u"starter"_s},
                                        {u"status"_s, u"active"_s},
                                        {u"current_period_end"_s, u"2027-01-12T12:00:00Z"_s}}},
        {u"access"_s, QJsonObject{{u"can_read"_s, true}, {u"can_write"_s, true}}},
        {u"limits"_s, QJsonObject{{u"max_storage_bytes"_s, 20 * 1024 * 1024},
                                  {u"max_snapshot_bytes"_s, 10 * 1024 * 1024},
                                  {u"max_snapshots"_s, 50}}},
        {u"usage"_s, QJsonObject{{u"bytes"_s, 512 * 1024}, {u"snapshots"_s, 1}}},
    };
    QList<Stored> backups;
    // The valid tokens
    QStringList tokens{u"token"_s};
    // If it returns a response, this one is used instead
    std::function<std::optional<HttpResponse>(const HttpRequest &)> before;
    // The number of polls before the sign-in is approved
    int polls = 0;
    // The number of backups per page
    int pageSize = 50;

    // How long YASB waits for a response
    std::chrono::milliseconds patience = LONGEST_WAIT;

    FakeBar bar;
    QList<bool> scheduled;
    QString scheduleFailure;
    QList<win::Toast> toasts;
    QStringList opened;

    static HttpResponse error(int status, const QString &code, const QString &message = u"No"_s)
    {
        return HttpResponse::json({{u"error"_s, QJsonObject{{u"code"_s, code}, {u"message"_s, message}}}}, status);
    }

private:
    HttpResponse answer(const HttpRequest &request)
    {
        if (before) {
            if (const auto other = before(request))
                return *other;
        }
        const QString call = request.method + u' ' + request.path();
        if (call == u"POST /v1/device/code"_s) {
            return HttpResponse::json({{u"device_code"_s, u"d1"_s},
                                       {u"user_code"_s, u"ABCD-1234"_s},
                                       {u"verification_uri_complete"_s, u"https://cloud.yasb.dev/device?code=ABCD"_s}});
        }
        if (call == u"POST /v1/device/token"_s) {
            return polls-- > 0 ? error(400, u"authorization_pending"_s) : HttpResponse::json(signInAnswer());
        }
        if (!tokens.contains(QString::fromLatin1(request.headers.value("authorization")).section(u' ', 1)))
            return error(401, u"unauthenticated"_s, u"Session has expired"_s);
        if (call == u"POST /v1/auth/logout"_s) {
            tokens.clear();
            return {204};
        }
        if (call == u"GET /v1/me"_s)
            return HttpResponse::json(account);
        if (call == u"GET /v1/backups"_s)
            return page(request);
        if (call == u"POST /v1/backups"_s) {
            QJsonObject data = request.json();
            data[u"id"_s] = u"%1"_s.arg(++m_lastId, 32, 16, u'0');
            data[u"created_at"_s] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            backups.prepend({data, {}});
            return HttpResponse::json({{u"backup_id"_s, data[u"id"_s]}}, 201);
        }
        const QStringList parts = request.path().split(u'/');
        const auto stored = std::ranges::find_if(
            backups, [&](const Stored &backup) { return backup.data[u"id"_s].toString().startsWith(parts.value(3)); });
        if (stored == backups.end())
            return error(404, u"not_found"_s, u"There is no such backup"_s);
        if (parts.value(4) == u"content"_s)
            return content(request, *stored);
        if (parts.value(4) == u"share"_s) {
            if (request.method == u"DELETE"_s) {
                stored->data.remove(u"share"_s);
                return {204};
            }
            const QJsonObject share{{u"url"_s, u"https://cloud.yasb.dev/s/1"_s}};
            stored->data[u"share"_s] = share;
            return HttpResponse::json(share);
        }
        if (request.method == u"DELETE"_s) {
            backups.erase(stored);
            return {204};
        }
        if (request.method == u"PATCH"_s)
            stored->data[u"note"_s] = request.json()[u"note"_s];
        return HttpResponse::json(stored->data);
    }

    HttpResponse content(const HttpRequest &request, Stored &stored)
    {
        if (request.method == u"GET"_s)
            return {200, stored.content};
        const QByteArray hash = QCryptographicHash::hash(request.body, QCryptographicHash::Sha256).toHex();
        if (stored.data[u"sha256"_s].toString().toLatin1() != hash
            || stored.data[u"size_bytes"_s].toInteger() != request.body.size())
            return error(400, u"mismatch"_s, u"The upload is not what was announced"_s);
        stored.content = request.body;
        return HttpResponse::json({});
    }

    HttpResponse page(const HttpRequest &request) const
    {
        QJsonArray found;
        for (const Stored &stored : backups) {
            if (stored.data[u"note"_s].toString().contains(request.query(u"search"_s)))
                found.append(stored.data);
        }
        const int offset = request.query(u"offset"_s).toInt(), total = int(found.size());
        QJsonArray shown;
        for (int index = offset; index < qMin(total, offset + pageSize); ++index)
            shown.append(found[index]);
        return HttpResponse::json({{u"backups"_s, shown}, {u"total"_s, total}, {u"offset"_s, offset}});
    }

    FakeHttp m_http;
    int m_lastId = 0;
};

} // namespace testkit
