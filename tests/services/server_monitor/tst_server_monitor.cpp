#include "core/json_file.h"
#include "services/common/http.h"
#include "services/server_monitor/saved_servers.h"
#include "services/server_monitor/server_checks.h"
#include "support/fake_http.h"
#include "support/testing.h"

#include <QNetworkProxyFactory>
#include <QSslCertificate>
#include <QSslKey>

namespace {

// A self-signed certificate for localhost that is only used in these tests
const QByteArray CERTIFICATE("-----BEGIN CERTIFICATE-----\n"
                             "MIIDCTCCAfGgAwIBAgIUEOhX10jtoZ6x9+xSSd6SKKhIbdQwDQYJKoZIhvcNAQEL\n"
                             "BQAwFDESMBAGA1UEAwwJbG9jYWxob3N0MB4XDTI2MTIzMDAzMDgzMloXDTM2MTIy\n"
                             "NzAzMDgzMlowFDESMBAGA1UEAwwJbG9jYWxob3N0MIIBIjANBgkqhkiG9w0BAQEF\n"
                             "AAOCAQ8AMIIBCgKCAQEAwtsLRUoUChC5M9knnq+2qHF7g2MZ8F4x8TubJd5wXj4m\n"
                             "Swq8QVHPRylyttGVp3HfNzWefe7Oip9mS+1Prb082UYUfbqUGXD5biUCvJK/bOUW\n"
                             "nOwvwy+AOBkf1bzN6MBT2Ey/9E73HMVn3+WYWQxMsx/RwAFCCSgBCZRl3qGe24MF\n"
                             "sstj1crC6r1jvQfZC0B+qEMhCxKUgWyAzTBWdastVI/m+kmYRPSEs/Yw50VIAMSX\n"
                             "vRfQIpM4R2emp78TUDGDc1tYCIgxA6PzBdmVCbAfUWY6wTPCoubjuaVfXsSJpiEM\n"
                             "vLahkk7YjcAKpi5FN3SJ5FBEkT1VE+vli31E+YgfvwIDAQABo1MwUTAdBgNVHQ4E\n"
                             "FgQUPCMdujnwNqIFvLrJhIb0lKwwD5EwHwYDVR0jBBgwFoAUPCMdujnwNqIFvLrJ\n"
                             "hIb0lKwwD5EwDwYDVR0TAQH/BAUwAwEB/zANBgkqhkiG9w0BAQsFAAOCAQEAYpo8\n"
                             "mVA9/Roq2hK+SiBPvt2iVSpB4zvyAMVz7Kd1AWyKGPUAAKnCydkQhqLPWta/KIt2\n"
                             "EzS76jO9wmb4/5lHG2GCPStx0n3ib1pQVJh1qBi31yRn3HObmMM9tKgzNZS2bQnK\n"
                             "yvcK8LcT9iSZeeosDpfY83Y+uPvHDISmAYhxjSe6wYyIGNreIZ469t/JYcYXRZrG\n"
                             "ofYzCwcsGCetfRZ72XTaiyFbH3yhaFkVYJJJqHMCMRg+p+ZREZt3Lb0pQppd663R\n"
                             "GRnZF+pxkYYHqx0a1o/XajbfsIB8/zLzGzFVQCkwbhhIipW9jO1uIQh8Rs6JigeO\n"
                             "c/71I+AFQOcW3+xztQ==\n"
                             "-----END CERTIFICATE-----\n");
const QByteArray KEY("-----BEGIN PRIVATE KEY-----\n"
                     "MIIEvgIBADANBgkqhkiG9w0BAQEFAASCBKgwggSkAgEAAoIBAQDC2wtFShQKELkz\n"
                     "2Seer7aocXuDYxnwXjHxO5sl3nBePiZLCrxBUc9HKXK20ZWncd83NZ597s6Kn2ZL\n"
                     "7U+tvTzZRhR9upQZcPluJQK8kr9s5Rac7C/DL4A4GR/VvM3owFPYTL/0TvccxWff\n"
                     "5ZhZDEyzH9HAAUIJKAEJlGXeoZ7bgwWyy2PVysLqvWO9B9kLQH6oQyELEpSBbIDN\n"
                     "MFZ1qy1Uj+b6SZhE9ISz9jDnRUgAxJe9F9AikzhHZ6anvxNQMYNzW1gIiDEDo/MF\n"
                     "2ZUJsB9RZjrBM8Ki5uO5pV9exImmIQy8tqGSTtiNwAqmLkU3dInkUESRPVUT6+WL\n"
                     "fUT5iB+/AgMBAAECggEAAf33SYgOWGP/YLZRn1+wgFxYpOk4dKqh3BN97I8vmucL\n"
                     "wSyk7A4IDnQwBgpyeznAzHGx4xuz5NroUtJkRCRxIM+Emhx0MyZihmu+cWsWpehZ\n"
                     "qNUJT/eGWgx3tNmvSTfeI5H1TGwaPqMOAs34FsD3b8VdgZcBs9JC4HQx7mq8kwXp\n"
                     "UCmbEIuoOena3SqLmg4EKGmUa4yg9dMnvnaEst0VGbQFL3IISAHlxdaRuv/m3WWF\n"
                     "1zWRkBCJnHvXmMUGaDcZlGAMIs/+gByhZRs9LfZtkO+aBt8iuGIkGuK3nAs9fO3P\n"
                     "XuNjSlH3dEeH3NaoFEwNXSXRVKMFDapkDnJ6BHbIUQKBgQDr+FDc8Bg1r4vf+YU6\n"
                     "MFWba0YnFkirCY+46vx+n0t4JJysco1PeaswZCU2ISoNyxMreByoeCagOENy1YA2\n"
                     "qCKqDjxoW8lB6nYpj99pMJsUi3wCT3ELxt7jxkRCNA6P4twU3FGwHm8oaxpSWBM+\n"
                     "9dG70XZnPP/fv8HP2MiawtGc6wKBgQDTZU28VP3pGMY7imwqeHwAHP4vyBDJMwrL\n"
                     "2bJAxB4AinWQUoq3lbm/ZdjJRFYe96V8zTsND0Hsfif+GE/9CtNSVfrTElT5waFd\n"
                     "z+h8ZFAQXYpUicUpq48SqbQ4Yu93yaarMRuDhbvbmXuixFrdY/lJaYQX/0hGc7VF\n"
                     "hWpcrBdDfQKBgQCWY2Pl638CeCcFT9mBBF0K+It1TdZya12V1O2nJY7Lu0m+/iLh\n"
                     "jAF2jdzJasmKkOpeweZB2JGFe1ZBUaCtNOsixn/pYtYZlHxKcM9KExhDN8KJFmhN\n"
                     "wSk8sZe/Ob4uJb9t7ByDymG9uMTFxiw97B0HPq/fjBjnWScEeH0hZRiCkQKBgQCc\n"
                     "cPfaTDur6T2qioIJ3ChIHSyvR6vEehWfTnfwHjLly5G9QJiPzCouTrzkFcJ2IGdD\n"
                     "uM3emE/9KE+IZ42qgfxpjl+VHJfuTTGSL26pv8LQmajpbxuN/vxen2BT6kO1rnG9\n"
                     "dxYZezrPBQLOLengtT+i6IdtCur92FtqG5XfBywgMQKBgGnkLYlm7vtqsESChBUX\n"
                     "3U+gxC+HY9mL7xmytQne3QY6xDLi6umxEoPl775J1IUQxuWWD0N45j4M0Xlfjkt7\n"
                     "s5fTQaO/UejneyIMSZyzVKKQuxuP7fEBic4zHf0CG2eaYtN91sbsrxsFI6Ejfg2v\n"
                     "hHT8irSghY7+KJQO55MC6FNG\n"
                     "-----END PRIVATE KEY-----\n");

QSslConfiguration tls()
{
    QSslConfiguration configuration = QSslConfiguration::defaultConfiguration();
    configuration.setLocalCertificate(QSslCertificate(CERTIFICATE));
    configuration.setPrivateKey(QSslKey(KEY, QSsl::Rsa));
    return configuration;
}

// GET /<status> returns this status, /to redirects to redirectTo and /never doesn't respond
class Site : public testkit::FakeHttp
{
public:
    explicit Site(const QSslConfiguration &tls = {}, const QHostAddress &address = QHostAddress::LocalHost)
        : FakeHttp([this](const testkit::HttpRequest &request) { return answer(request); }, tls, address)
    {
    }
    QString redirectTo;

private:
    testkit::HttpResponse answer(const testkit::HttpRequest &request) const
    {
        const QString path = request.path().mid(1);
        if (path == u"to")
            return {301, {}, {"Location: " + redirectTo.toUtf8()}};
        if (path == u"never")
            return {0};
        return {path.isEmpty() ? 200 : path.toInt(), "page"};
    }
};

ServerStatus check(const QString &url, const ServerCheckOptions &options = {})
{
    ServerCheck check(url, options);
    std::optional<ServerStatus> found;
    QObject::connect(&check, &ServerCheck::finished, [&](const ServerStatus &status) { found = status; });
    check.start();
    [&] { QTRY_VERIFY_WITH_TIMEOUT(found, 8000); }();
    return found.value_or(ServerStatus{});
}

QStringList shown(const ServerChecks &checks)
{
    QStringList servers;
    for (const QVariant &result : checks.results()) {
        const QVariantMap server = result.toMap();
        servers.append(server[u"name"_s].toString() + (server[u"saved"_s].toBool() ? u" (saved)"_s : QString()));
    }
    return servers;
}

// Counts the proxy lookups on the GUI thread and on other threads
class ProxyQuestions : public QNetworkProxyFactory
{
public:
    static inline std::atomic<int> onGuiThread = 0;
    static inline std::atomic<int> elsewhere = 0;

    QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &) override
    {
        ++(QThread::isMainThread() ? onGuiThread : elsewhere);
        return {QNetworkProxy::NoProxy};
    }
};

void start(ServerChecks &checks, const QVariantList &servers)
{
    checks.configure(servers, true, false, 5, 60, 30, false, false);
}

} // namespace

class TestServerMonitor : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void anAddressKeepsItsOwnScheme()
    {
        QCOMPARE(serverUrl(u" example.com "_s, true), u"https://example.com"_s);
        QCOMPARE(serverUrl(u"//example.com"_s, false), u"http://example.com"_s);
        QCOMPARE(serverUrl(u"http://example.com"_s, true), u"http://example.com"_s);
        QCOMPARE(serverUrl(u"localhost:8080"_s, false), u"http://localhost:8080"_s);
        QCOMPARE(Server::from({}, u"example.com"_s, true).name, u"example.com"_s);
    }

    void onlyItsOwnErrorsMakeAServerOffline()
    {
        const Site site;
        const ServerStatus fine = check(site.url());
        QVERIFY(fine.online && fine.responseTime && !fine.sslDays);
        QCOMPARE(fine.responseCode, 200);
        QCOMPARE(site.requests[0].headers.value("user-agent"), "YASB Server Monitor");
        QVERIFY(check(site.url(u"/404"_s)).online);
        const ServerStatus broken = check(site.url(u"/503"_s));
        QVERIFY(!broken.online);
        QCOMPARE(broken.responseCode, 503);
    }

    void aServerThatDoesNotAnswerIsOffline()
    {
        int port = 0;
        {
            const Site gone;
            port = gone.port();
        }
        const ServerStatus closed = check(u"http://127.0.0.1:%1"_s.arg(port));
        QVERIFY(!closed.online && !closed.responseCode && !closed.responseTime);
        const Site site;
        QVERIFY(!check(site.url(u"/never"_s), {.timeout = 1}).responseCode);
        for (const QString &wrong : {u"ftp://example.com"_s, u"http://"_s, u"http://127.0.0.1:0"_s, u"http://a b"_s})
            QVERIFY(!check(wrong).online);
    }

    void anIpv6AddressWorks()
    {
        const Site site({}, QHostAddress::LocalHostIPv6);
        if (site.port() == 0)
            QSKIP("This PC has no IPv6");
        QVERIFY(check(u"http://[::1]:%1"_s.arg(site.port())).online);
    }

    void aCertificateTellsItsDays()
    {
        const Site site(tls());
        const QDateTime end = QSslCertificate(CERTIFICATE).expiryDate();
        const ServerStatus status = check(site.url(), {.sslVerify = false});
        QVERIFY(status.online);
        QCOMPARE(status.sslDays, int(QDateTime::currentDateTimeUtc().secsTo(end) / 86400));
        QVERIFY(!check(site.url(), {.sslVerify = false, .sslCheck = false}).sslDays);
        // The certificate wasn't signed by a trusted authority
        const ServerStatus refused = check(site.url());
        QVERIFY(!refused.online && !refused.sslDays);
    }

    void aRedirectIsFollowed()
    {
        const Site secure(tls());
        Site site;
        site.redirectTo = secure.url();
        const ServerStatus status = check(site.url(u"/to"_s), {.sslVerify = false});
        QVERIFY(status.online && !status.sslDays);
        QCOMPARE(status.responseCode, 200);
        Site back(tls());
        back.redirectTo = site.url();
        QCOMPARE(check(back.url(u"/to"_s), {.sslVerify = false}).responseCode, 200);
    }

    void warningsTellOfOfflineServersAndCertificates()
    {
        const ServerFeed::Key all{.sslWarning = 30, .notifyOffline = true, .notifySsl = true};
        const QList<ServerStatus> checked{{true, 5, 200, 10}, {false, {}, {}, {}}, {false, 5, 500, {}}};
        const QString offline = u"2 server(s) are offline"_s;
        const QString ending = u"Some servers have SSL certificates expiring soon"_s;
        QCOMPARE(ServerFeed::warnings(all, checked, false), QStringList({offline, ending}));
        QCOMPARE(ServerFeed::warnings(all, checked, true), QStringList(ending));
        QCOMPARE(ServerFeed::warnings({.sslWarning = 30}, checked, false), QStringList());
        QCOMPARE(ServerFeed::warnings(all, {{true, 5, 200, 30}}, false), QStringList());
    }

    void testProxyThread()
    {
        const testkit::Home home;
        // Qt skips the proxy lookup for localhost, so use a host name that can never exist
        const QString nowhere = u"http://yasb.invalid/"_s;
        QNetworkProxyFactory::setApplicationProxyFactory(new ProxyQuestions);
        const auto restore = qScopeGuard([] { QNetworkProxyFactory::setUseSystemConfiguration(true); });
        ServerChecks checks;
        start(checks, {nowhere});
        std::optional<int> status;
        http::send(this, "GET", QNetworkRequest(nowhere), {}, [&](const http::Reply &reply) { status = reply.status; });
        QTRY_COMPARE(status, 0);
        QTRY_VERIFY(ProxyQuestions::elsewhere >= 2);
        QCOMPARE(ProxyQuestions::onGuiThread, 0);
    }

    void widgetsWithTheSameServersShareTheChecks()
    {
        const testkit::Home home;
        const Site site;
        const QVariantList servers{QVariantMap{{u"name"_s, u"Router"_s}, {u"url"_s, site.url()}}, site.url(u"/404"_s)};
        ServerChecks first;
        ServerChecks second;
        QVERIFY(!first.configured());
        start(first, servers);
        start(second, servers);
        QVERIFY(first.configured());
        // The check is too fast to test this property after a delay
        bool wasLoading = false;
        connect(&first, &ServerChecks::changed, this, [&] { wasLoading |= first.loading(); });
        QTRY_VERIFY(!first.loading() && first.updated().isValid());
        QVERIFY(wasLoading);
        QCOMPARE(shown(first), QStringList({u"Router"_s, site.url(u"/404"_s)}));
        QCOMPARE(second.results(), first.results());
        QCOMPARE(site.requests.size(), 2);
    }

    void aServerAddedInThePopupIsSavedAndShownByEveryWidget()
    {
        const testkit::Home home;
        const QString file = paths::appData(u"services/server_monitor/servers.json"_s);
        const Site site;
        ServerChecks first;
        ServerChecks second;
        start(first, {site.url()});
        start(second, {});
        QTRY_COMPARE(first.results().size(), 1);
        first.saveServer({}, {}, site.url(u"/404"_s), u"Mine"_s);
        QTRY_COMPARE(shown(first), QStringList({site.url(), u"Mine (saved)"_s}));
        QTRY_COMPARE(shown(second), QStringList(u"Mine (saved)"_s));
        QVERIFY(!first.loading());
        // The first server isn't checked again
        QCOMPARE(std::ranges::count(site.requests, u"/404"_s, &testkit::HttpRequest::path), 2);
        QCOMPARE(site.requests.size(), 3);
        QCOMPARE(readJsonArray(file),
                 QJsonArray({QJsonObject{{u"name"_s, u"Mine"_s}, {u"url"_s, site.url(u"/404"_s)}}}));

        first.saveServer(site.url(u"/404"_s), u"Mine"_s, site.url(u"/404"_s), u"Renamed"_s);
        QTRY_COMPARE(shown(second), QStringList(u"Renamed (saved)"_s));
        first.removeServer(site.url(u"/404"_s), u"Renamed"_s);
        QVERIFY(!second.configured());
        QCOMPARE(readJsonArray(file), QJsonArray());
        QCOMPARE(shown(first), QStringList(site.url()));
    }
};

YASB_TEST(TestServerMonitor)
#include "tst_server_monitor.moc"
