// Tests the results and actions of each provider with its own files, programs and server

#include "core/json_file.h"
#include "services/github/github_account.h"
#include "services/github/github_api.h"
#include "services/quick_launch/launcher.h"
#include "support/fake_http.h"

#include <QClipboard>
#include <QMimeData>
#include <QProcess>

#include <winsqlite/winsqlite3.h>

using testkit::HttpRequest;
using testkit::HttpResponse;
using testkit::Launcher;

namespace {

QString clipboardText()
{
    return QGuiApplication::clipboard()->text();
}

QByteArray data(const QString &file)
{
    return testkit::read(QStringLiteral(TEST_DATA "/data/") + file);
}

} // namespace

class TestQuickLaunchProviders : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        testkit::failOnWarnings();
        m_answer = [](const HttpRequest &) { return HttpResponse{404, {}}; };
        m_server.requests.clear();
        QDir(m_home.path(u"local"_s)).removeRecursively();
        QDir().mkpath(m_home.path(u"local"_s));
        QGuiApplication::clipboard()->clear();
    }

    void aResultIsCopied()
    {
        Launcher launcher(u"calculator"_s);
        launcher.find(u"! 6*7"_s);
        QVERIFY(launcher.pick(0));
        QTRY_COMPARE(clipboardText(), u"42"_s);
        // Selecting a hint does nothing
        launcher.find(u"! 6*"_s);
        QVERIFY(!launcher.pick(0));
        QCOMPARE(clipboardText(), u"42"_s);
    }

    void unitsAreConverted()
    {
        Launcher launcher(u"unit_converter"_s);
        QCOMPARE(launcher.find(u"! 10 kg to lb"_s), QStringList{u"22.0462 Pounds"_s});
        QCOMPARE(launcher.find(u"! -40 c to f"_s), QStringList{u"-40 Fahrenheit"_s});
        QCOMPARE(launcher.find(u"! 32 f to c"_s), QStringList{u"0 Celsius"_s});
        QCOMPARE(launcher.find(u"! 1,500 g"_s).size(), 6);
        QCOMPARE(launcher.find(u"! 1 kg to m"_s), QStringList{u"Cannot convert Kilograms to m"_s});
    }

    void currenciesAreConverted()
    {
        m_answer = [](const HttpRequest &) {
            return HttpResponse{
                200, R"(<?xml version="1.0"?><Envelope xmlns="x"><Cube><Cube time="2026-12-30">)"
                     R"(<Cube currency="USD" rate="1.25"/><Cube currency="JPY" rate="150"/></Cube></Cube></Envelope>)"};
        };
        const QVariantMap options{{u"server"_s, m_server.url(u"/rates"_s)}};
        {
            Launcher launcher(u"currency"_s, options);
            QCOMPARE(launcher.find(u"! 100 usd eur"_s), QStringList{u"€80 EUR"_s});
            QCOMPARE(launcher.column("description"), QStringList{u"100 USD -> EUR · Rate: 0.8"_s});
            QCOMPARE(launcher.find(u"! usd to jpy"_s), QStringList{u"¥120 JPY"_s});
            QCOMPARE(launcher.find(u"! 1 usd xyz"_s), QStringList{u"Unknown currency: XYZ"_s});
            QCOMPARE(launcher.find(u"! us"_s), QStringList{u"USD"_s});
        }
        Launcher::settle();
        // The next launcher loads the rates from the file
        Launcher launcher(u"currency"_s, options);
        QCOMPARE(launcher.find(u"! 100 usd eur"_s), QStringList{u"€80 EUR"_s});
        QCOMPARE(m_server.requests.size(), 1);
    }

    void oldRatesAreBetterThanNone()
    {
        writeJson(paths::appData(u"services/quick_launch/currency_rates.json"_s),
                  QJsonObject{{u"rates"_s, QJsonObject{{u"USD"_s, 2.0}}}, {u"timestamp"_s, 1000}});
        testkit::expectLog(QtWarningMsg, u"Could not read the currency rates"_s);
        const testkit::LogWatch failed(u"Could not read the currency rates"_s);
        Launcher launcher(u"currency"_s, {{u"server"_s, m_server.url()}});
        QCOMPARE(launcher.find(u"! 10 eur usd"_s), QStringList{u"$20 USD"_s});
        QVERIFY(failed.wait());
        QCOMPARE(launcher.find(u"! 20 eur usd"_s), QStringList{u"$40 USD"_s});
        QCOMPARE(m_server.requests.size(), 1);
    }

    void pricesFromBinance()
    {
        m_answer = [](const HttpRequest &) {
            return HttpResponse{200,
                                R"([{"symbol":"BTCUSDT","price":"50000.00"},{"symbol":"DOGEUSDT","price":"0.001"}])"};
        };
        Launcher launcher(u"binance"_s,
                          {{u"domain"_s, m_server.url()}, {u"pairs"_s, QStringList{u"btc/usdt"_s, u"doge/usdt"_s}}});
        QCOMPARE(launcher.find(u"! 2.5 btc"_s), QStringList{u"2.5 BTC = 125,000.00 USDT"_s});
        QCOMPARE(launcher.find(u"! 1k doge to usdt"_s), QStringList{u"1000 DOGE = 1.00 USDT"_s});
        QCOMPARE(launcher.find(u"! "_s).size(), 2);
        QCOMPARE(launcher.find(u"! xyz"_s), QStringList{u"No matching pairs"_s});
        QCOMPARE(m_server.requests.size(), 1);
    }

    void binanceSaysWhatIsWrong()
    {
        m_answer = [](const HttpRequest &) { return HttpResponse{429, {}}; };
        testkit::expectLog(QtWarningMsg, u"Could not read the prices from Binance"_s);
        Launcher launcher(u"binance"_s, {{u"domain"_s, m_server.url()}});
        QCOMPARE(launcher.find(u"! btc"_s), QStringList{u"Crypto prices unavailable"_s});
        QCOMPARE(launcher.column("description"),
                 QStringList{u"API Error: Rate limit reached. Please wait a moment."_s});
    }

    void storiesOfHackerNews()
    {
        m_answer = [](const HttpRequest &) { return HttpResponse{200, data(u"stories.xml"_s)}; };
        const QVariantMap options{{u"server"_s, m_server.url()}, {u"max_items"_s, 5}};
        Launcher launcher(u"hacker_news"_s, options);
        QCOMPARE(launcher.find(u"! "_s).size(), 8);
        QCOMPARE(launcher.find(u"! best"_s), QStringList{u"A & B"_s});
        QCOMPARE(launcher.column("description"), QStringList{u"12 points │ 3 comments │ by ann │ Jan 01, 2019"_s});
        QCOMPARE(m_server.requests.last().url, QUrl(u"/best?count=5"_s));
        // There isn't a request for every letter
        for (const QString &text : {u"! show q"_s, u"! show qt"_s, u"! show qt &"_s})
            launcher.search.search(text);
        QCOMPARE(launcher.wait(), QStringList{u"A & B"_s});
        QCOMPARE(m_server.requests.size(), 2);
        QCOMPARE(m_server.requests.last().query(u"q"_s), u"qt &"_s);
        QVERIFY(!launcher.pickAction(0, u"copy_url"_s));
        QTRY_COMPARE(clipboardText(), u"https://example.com/a"_s);
        launcher.find(u"! best"_s);
        QCOMPARE(m_server.requests.size(), 2);
    }

    void withoutAConnectionStoriesSaySo()
    {
        testkit::expectLog(QtWarningMsg, u"Could not load the stories of Hacker News"_s);
        Launcher launcher(u"hacker_news"_s, {{u"server"_s, m_server.url()}});
        QCOMPARE(launcher.find(u"! best"_s), QStringList{u"Failed to load stories"_s});
    }

    void developerTools()
    {
        Launcher launcher(u"dev_tools"_s);
        QCOMPARE(launcher.find(u"! hash hello"_s).first(), u"5d41402abc4b2a76b9719d911017c592"_s);
        QCOMPARE(launcher.find(u"! base64 aGVsbG8="_s).last(), u"hello"_s);
        QCOMPARE(launcher.find(u"! url a b&c"_s).first(), u"a%20b%26c"_s);
        QCOMPARE(launcher.find(u"! ts 0"_s)[3], u"UTC: 1970-01-01 00:00:00"_s);
        QVERIFY(launcher.find(u"! ts 2026-12-30"_s).contains(u"Unix: 1798588800"_s));
        const QStringList ids = launcher.find(u"! uuid 20"_s);
        QCOMPARE(QSet(ids.begin(), ids.end()).size(), 20);
        const QStringList passwords = launcher.find(u"! pw 24"_s);
        QCOMPARE(passwords[0].size(), 24);
        QVERIFY(launcher.find(u"! pw 24"_s)[0] != passwords[0]);
        QVERIFY(launcher.pick(0));
        QTRY_COMPARE(clipboardText().size(), 24);
        QCOMPARE(launcher.find(u"! jwt a.eyJleHAiOjB9.b"_s),
                 (QStringList{u"JWT Payload"_s, u"exp: 0 (1970-01-01 00:00:00 UTC)"_s}));
        QCOMPARE(launcher.find(u"! lorem"_s).size(), 7);
    }

    void addressesOfNetworks()
    {
        Launcher launcher(u"ip_info"_s);
        QCOMPARE(launcher.find(u"! calc 192.168.1.77/24"_s),
                 (QStringList{u"Network: 192.168.1.0"_s, u"Broadcast: 192.168.1.255"_s, u"Netmask: 255.255.255.0"_s,
                              u"Wildcard: 0.0.0.255"_s, u"Total Hosts: 254"_s,
                              u"Host Range: 192.168.1.1 - 192.168.1.254"_s, u"CIDR: 192.168.1.0/24"_s}));
        QCOMPARE(launcher.find(u"! calc 0.0.0.0/0"_s)[4], u"Total Hosts: 4,294,967,294"_s);
        const QStringList facts = launcher.find(u"! check 2001:db8::1"_s);
        QVERIFY(facts.contains(u"Expanded: 2001:0db8:0000:0000:0000:0000:0000:0001"_s));
        QVERIFY(facts.contains(u"Integer: 42540766411282592856903984951653826561"_s));
        QCOMPARE(launcher.find(u"! check 1.2.3"_s), QStringList{u"Invalid IP address"_s});
        QVERIFY(launcher.find(u"! dns localhost"_s).contains(u"IPv4: 127.0.0.1"_s));
        QVERIFY(launcher.find(u"! info"_s).first().startsWith(u"Hostname: "_s));
    }

    void thePublicAddress()
    {
        m_answer = [](const HttpRequest &) {
            return HttpResponse{
                200, R"({"query":"1.2.3.4","isp":"Net","org":"Net","city":"Oslo","regionName":"","country":"Norway"})"};
        };
        Launcher launcher(u"ip_info"_s, {{u"server"_s, m_server.url()}});
        QCOMPARE(launcher.find(u"! public"_s),
                 (QStringList{u"Public IP: 1.2.3.4"_s, u"ISP: Net"_s, u"Location: Oslo, Norway"_s}));
    }

    void portsAndTheirPrograms()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QString port = QString::number(server.serverPort());
        Launcher launcher(u"port_viewer"_s);
        const QStringList rows = launcher.find(u"! tcp "_s + port);
        QCOMPARE(rows, QStringList{u"TCP 127.0.0.1:%1  (tst_quick_launch_providers.exe)"_s.arg(port)});
        QVERIFY(launcher.column("description")
                    .first()
                    .startsWith(u"LISTENING, PID %1"_s.arg(QCoreApplication::applicationPid())));
        QVERIFY(launcher.find(u"! udp "_s + port + u" tst_quick_launch"_s).first().startsWith(u"No matching"_s));
    }

    void aProgramIsEnded()
    {
        // A unique name, so that no other file on this PC and no parallel test run has it
        const QString name = u"yasb-test-%1.exe"_s.arg(QCoreApplication::applicationPid());
        const QString program = m_home.path(name);
        QVERIFY(QFile::copy(qEnvironmentVariable("SYSTEMROOT") + u"/System32/ping.exe"_s, program));
        QProcess process;
        process.start(program, {u"-n"_s, u"60"_s, u"127.0.0.1"_s});
        QVERIFY(process.waitForStarted());
        Launcher launcher(u"kill_process"_s);
        QCOMPARE(launcher.find(u"! "_s + name), QStringList{u"Kill "_s + name});
        QVERIFY(launcher.column("description").first().startsWith(u"1 process, "_s));
        QVERIFY(launcher.pick(0));
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QVERIFY(launcher.find(u"! "_s + name).isEmpty());
        // A system process that must not be ended
        QVERIFY(launcher.find(u"! csrss"_s).isEmpty());
    }

    void snippetsAreKept()
    {
        Launcher launcher(u"snippets"_s);
        QCOMPARE(launcher.find(u"! "_s), QStringList{u"Create new snippet"_s});
        QCOMPARE(launcher.search.preview(0)[u"kind"_s], u"edit"_s);
        launcher.search.previewAction(
            0, u"save_snippet"_s,
            {{u"title"_s, u"Mail"_s}, {u"content"_s, u"Hi {{username}}\n{{date:%Y}} {{other}} {{date:%Q}}"_s}});
        Launcher::settle();
        QCOMPARE(launcher.wait(), (QStringList{u"Mail"_s, u"Create new snippet"_s}));

        QVERIFY(!launcher.pickAction(0, u"copy"_s));
        QTRY_COMPARE(clipboardText(),
                     u"Hi %1\n%2 {{other}} {{date:%Q}}"_s.arg(qEnvironmentVariable("USERNAME"),
                                                              QString::number(QDate::currentDate().year())));
        launcher.pickAction(0, u"edit"_s);
        launcher.wait();
        QCOMPARE(launcher.search.preview(0)[u"kind"_s], u"edit"_s);
        launcher.search.previewAction(0, u"save_snippet"_s,
                                      {{u"title"_s, u" "_s}, {u"content"_s, u"{{clipboard}}!"_s}});
        Launcher::settle();
        QCOMPARE(launcher.wait().first(), u"Untitled"_s);
        QGuiApplication::clipboard()->setText(u"x"_s);
        launcher.pickAction(0, u"copy"_s);
        QTRY_COMPARE(clipboardText(), u"x!"_s);

        Launcher other(u"snippets"_s, {{u"type_delay"_s, 100}});
        QCOMPARE(other.find(u"! clip"_s), QStringList{u"Untitled"_s});
        other.pickAction(0, u"delete"_s);
        QCOMPARE(readJsonArray(paths::appData(u"services/quick_launch/snippets.json"_s)).size(), 0);
    }

    void sshConnections()
    {
        const QString file = m_home.path(u"ssh/config"_s);
        Launcher launcher(u"ssh"_s, {{u"ssh_config_path"_s, file}});
        QCOMPARE(launcher.find(u"! "_s), (QStringList{u"No SSH hosts found"_s, u"Add new connection"_s}));
        launcher.search.previewAction(
            1, u"save_ssh_connection"_s,
            {{u"host"_s, u"web"_s}, {u"hostname"_s, u"10.0.0.1"_s}, {u"user"_s, u"root"_s}, {u"port"_s, u"2222"_s}});
        Launcher::settle();
        QCOMPARE(launcher.wait(), (QStringList{u"web"_s, u"Add new connection"_s}));
        QCOMPARE(launcher.column("description").first(), u"10.0.0.1 · user: root · port: 2222"_s);
        launcher.pickAction(0, u"copy_cmd"_s);
        QTRY_COMPARE(clipboardText(), u"ssh -p 2222 root@10.0.0.1"_s);
        launcher.pickAction(0, u"edit"_s);
        launcher.wait();
        QCOMPARE(launcher.search.preview(0)[u"kind"_s], u"edit"_s);
        launcher.search.previewAction(0, u"save_ssh_connection"_s,
                                      {{u"host"_s, u"www"_s}, {u"hostname"_s, u"10.0.0.2"_s}});
        Launcher::settle();
        launcher.wait();
        QCOMPARE(testkit::read(file).replace("\r", ""), "Host www\n    HostName 10.0.0.2\n");
        QVERIFY(launcher.search.preview(0).isEmpty());
    }

    void profilesOfWindowsTerminal()
    {
        const QString package = u"Microsoft.WindowsTerminal_8wekyb3d8bbwe"_s, local = m_home.path(u"local/"_s);
        Launcher launcher(u"windows_terminal"_s);
        QCOMPARE(launcher.find(u"! "_s), QStringList{u"No Windows Terminal installation found"_s});
        testkit::write(local + u"Microsoft/WindowsApps/%1/wt.exe"_s.arg(package), "x");
        testkit::write(local + u"Packages/%1/LocalState/settings.json"_s.arg(package),
                       data(u"terminal_settings.json"_s));
        QCOMPARE(launcher.find(u"! "_s), QStringList{u"PowerShell"_s});
        QCOMPARE(launcher.search.contextActions(0).size(), 2);
        QCOMPARE(launcher.find(u"! x y"_s), QStringList{u"No matching profiles"_s});
    }

    void recentProjectsOfVsCode()
    {
        const QString file = m_home.path(u"state.vscdb"_s);
        const QByteArray entries = data(u"vscode_recents.json"_s);
        sqlite3 *database = nullptr;
        QCOMPARE(sqlite3_open(file.toUtf8().constData(), &database), SQLITE_OK);
        const QByteArray sql = "CREATE TABLE ItemTable (key TEXT, value BLOB);"
                               "INSERT INTO ItemTable VALUES ('history.recentlyOpenedPathsList', '"
                               + entries + "');";
        QCOMPARE(sqlite3_exec(database, sql.constData(), nullptr, nullptr, nullptr), SQLITE_OK);
        sqlite3_close(database);
        Launcher launcher(u"vscode"_s, {{u"state_storage_path"_s, file}});
        QCOMPARE(launcher.find(u"! "_s), (QStringList{u"Folders & Workspaces"_s, u"my app"_s, u"big.code-workspace"_s,
                                                      u"www [SSH: server]"_s, u"Files"_s, u"notes.md"_s}));
        QCOMPARE(launcher.column("description")[1], uR"(c:\Work\my app)"_s);
        QCOMPARE(launcher.column("description")[3], u"ssh-remote+server/var/www"_s);
        QCOMPARE(launcher.find(u"! myapp"_s), QStringList{u"my app"_s});
    }

    void bookmarksOfBrowsers()
    {
        testkit::write(m_home.path(u"local/Google/Chrome/User Data/Default/Bookmarks"_s), data(u"bookmarks.json"_s));
        qputenv("APPDATA", m_home.path(u"roaming"_s).toUtf8());
        const QString firefox = m_home.path(u"roaming/Mozilla/Firefox/Profiles/a.default"_s);
        QDir().mkpath(firefox);
        sqlite3 *database = nullptr;
        QCOMPARE(sqlite3_open((firefox + u"/places.sqlite"_s).toUtf8().constData(), &database), SQLITE_OK);
        QCOMPARE(sqlite3_exec(database,
                              "PRAGMA journal_mode=WAL; CREATE TABLE moz_places (id, url); CREATE TABLE moz_bookmarks "
                              "(type, title, fk);"
                              "INSERT INTO moz_places VALUES (1, 'https://mozilla.example'), (2, 'place:x');"
                              "INSERT INTO moz_bookmarks VALUES (1, 'Moz', 1), (1, 'Smart', 2), (2, 'Folder', NULL);",
                              nullptr, nullptr, nullptr),
                 SQLITE_OK);
        Launcher launcher(u"bookmarks"_s);
        // Also finds entries that are only in the -wal file while Firefox is running
        QCOMPARE(launcher.find(u"! "_s), (QStringList{u"Qt"_s, u"https://hn.example"_s, u"Moz"_s}));
        QCOMPARE(launcher.column("description")[1], u"Chrome  •  Bar/News  •  https://hn.example"_s);
        QCOMPARE(launcher.find(u"! news"_s), QStringList{u"https://hn.example"_s});
        sqlite3_close(database);
        Launcher one(u"bookmarks"_s, {{u"browser"_s, u"chrome"_s}});
        QCOMPARE(one.find(u"! "_s).size(), 2);
    }

    void filesByName()
    {
        const QString path = m_home.path(u"files/yasb test file.txt"_s);
        testkit::write(path, QByteArray(2048, 'x'));
        const QString folder = QDir::toNativeSeparators(QFileInfo(path).path());
        Launcher launcher(u"file_search"_s, {{u"backend"_s, u"disk"_s}});
        QCOMPARE(launcher.find(u"! "_s), QStringList{u"Search files and folders"_s});
        QCOMPARE(launcher.find(u"! %1\\ test file"_s.arg(folder)), QStringList{u"yasb test file.txt"_s});
        QVERIFY(launcher.column("description").first().startsWith(u"2.0 KB - "_s));
        QCOMPARE(launcher.column("path").first(), QDir::toNativeSeparators(path));
        QCOMPARE(launcher.search.preview(0)[u"metadata"_s].toStringList().size(), 6);
        QVERIFY(!launcher.pickAction(0, u"copy_path"_s));
        QTRY_COMPARE(clipboardText(), QDir::toNativeSeparators(path));
        launcher.pickAction(0, u"copy_file"_s);
        QTRY_COMPARE(QGuiApplication::clipboard()->mimeData()->urls(), QList{QUrl::fromLocalFile(path)});
        // A deleted file isn't opened
        QVERIFY(QFile::remove(path));
        QVERIFY(!launcher.pick(0));
    }

    void wslStartsAndStops()
    {
        // Replaces wsl.exe and uses a file to remember whether Ubuntu is running
        const QString program = m_home.path(u"wsl/wsl.cmd"_s);
        testkit::write(program,
                       "@echo off\r\ncd /d \"%~dp0\"\r\n"
                       "if \"%1\"==\"--status\" exit /b 0\r\n"
                       "if \"%1\"==\"--terminate\" del running & exit /b 0\r\n"
                       "if \"%1\"==\"-d\" echo Ubuntu>running& exit /b 0\r\n"
                       "if \"%2\"==\"--verbose\" (echo   NAME      STATE      VERSION& echo * Ubuntu    Stopped    2& "
                       "exit /b 0)\r\n"
                       "if \"%2\"==\"--running\" (if exist running (type running& exit /b 0) else exit /b 1)\r\n"
                       "if \"%2\"==\"--online\" (echo NAME      FRIENDLY NAME& echo Ubuntu    Ubuntu& echo Arch      "
                       "Arch Linux& exit /b 0)\r\n"
                       "exit /b 1\r\n");
        Launcher launcher(u"wsl"_s, {{u"program"_s, program}});
        launcher.find(u"! "_s);
        const QStringList all{u"Installed Distributions"_s, u"Ubuntu"_s, u"Available Online"_s, u"Arch"_s};
        QTRY_COMPARE(launcher.column("title"), all);
        QCOMPARE(launcher.column("description")[1], u"Stopped · WSL2 · Default · Enter to Start"_s);
        QVERIFY(!launcher.pick(1));
        QTRY_COMPARE(launcher.column("description").value(1), u"Running · WSL2 · Default · Enter to Stop"_s);
        QVERIFY(QFileInfo::exists(m_home.path(u"wsl/running"_s)));
        launcher.pickAction(1, u"stop"_s);
        QTRY_VERIFY(launcher.column("description").value(1).startsWith(u"Stopped"_s));
        QVERIFY(!QFileInfo::exists(m_home.path(u"wsl/running"_s)));
    }

    void withoutWslItOffersToInstallIt()
    {
        const QString program = m_home.path(u"wsl/none.cmd"_s);
        testkit::write(program, "@exit /b 50\r\n");
        Launcher launcher(u"wsl"_s, {{u"program"_s, program}});
        QCOMPARE(launcher.find(u"! "_s), QStringList{u"WSL is not installed"_s});
    }

    void notificationsOfGitHub()
    {
        github::setServer(m_server.url());
        m_answer = [](const HttpRequest &request) {
            if (request.path() == u"/notifications" && request.method == u"GET")
                return HttpResponse{200, data(u"github_notifications.json"_s)};
            return HttpResponse{205, {}};
        };
        Launcher launcher(u"github_notifications"_s, {{u"token"_s, u"t"_s}});
        const QStringList all{u"Unread"_s, u"Issue: Crash"_s, u"Read"_s, u"Release: v1"_s};
        QCOMPARE(launcher.find(u"! "_s), all);
        QVERIFY(launcher.column("description")[1].startsWith(u"#7 · a/b · Mentioned"_s));
        QCOMPARE(launcher.find(u"! a/c"_s), QStringList{u"Release: v1"_s});
        launcher.find(u"! "_s);
        // GitHub is notified, and all other widgets with these notifications are updated
        QSignalSpy marked(&github::Reads::instance(), &github::Reads::marked);
        QVERIFY(!launcher.pickAction(1, u"mark_read"_s));
        QTRY_COMPARE(launcher.column("title"), (QStringList{u"Issue: Crash"_s, u"Release: v1"_s}));
        QCOMPARE(marked.size(), 1);
        QTRY_COMPARE(m_server.requests.last().path(), u"/notifications/threads/1"_s);
        github::setServer({});
    }

    void signingInToGitHub()
    {
        github::setServer(m_server.url());
        qunsetenv("YASB_GITHUB_TOKEN");
        m_answer = [](const HttpRequest &request) {
            if (request.path() == u"/login/device/code")
                return HttpResponse::json({{u"device_code"_s, u"d"_s},
                                           {u"user_code"_s, u"AB-12"_s},
                                           {u"verification_uri"_s, u"https://github.com/login/device"_s},
                                           {u"interval"_s, 5}});
            return HttpResponse{200, "[]"};
        };
        Launcher launcher(u"github_notifications"_s);
        QCOMPARE(launcher.find(u"! "_s), QStringList{u"Sign in to GitHub"_s});
        QVERIFY(!launcher.pick(0));
        QTRY_COMPARE(launcher.column("title"), (QStringList{u"Enter AB-12 on GitHub"_s, u"Cancel sign-in"_s}));
        launcher.pick(1);
        QTRY_COMPARE(launcher.column("title"), QStringList{u"Sign in to GitHub"_s});
        // The token was set in the popup of the GitHub widget
        GitHubAccount::instance().setToken(u"secret"_s);
        QCOMPARE(launcher.find(u"! "_s), QStringList{u"No notifications"_s});
        github::setServer({});
    }

private:
    const testkit::Home m_home;
    testkit::FakeHttp::Answer m_answer;
    testkit::FakeHttp m_server{[this](const HttpRequest &request) { return m_answer(request); }};
};

YASB_TEST(TestQuickLaunchProviders)
#include "tst_quick_launch_providers.moc"
