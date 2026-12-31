#include "cli/cloud.h"

#include "cli/console.h"
#include "cloud/cloud_settings.h"
#include "cloud/operations.h"
#include "cloud/sign_in.h"
#include "services/common/http.h"

#include <QDir>
#include <QRegularExpression>

using background::Failure;
using cloud::Backup;

namespace {

// The largest page size the server allows
constexpr int PAGE = 50;
// How many of the 32 characters of an ID are shown. The server also accepts such a short ID.
constexpr int SHORT_ID = 12;
constexpr int NOTE_COLUMNS = 24;

int columnsOf(char32_t character)
{
    static constexpr std::pair<char32_t, char32_t> wide[] = {
        {0x1100, 0x115F},   {0x231A, 0x231B},   {0x23E9, 0x23EC},   {0x2614, 0x2615},   {0x2648, 0x2653},
        {0x26AA, 0x26AB},   {0x26BD, 0x26BE},   {0x2705, 0x2705},   {0x270A, 0x270B},   {0x2728, 0x2728},
        {0x274C, 0x274C},   {0x2753, 0x2755},   {0x2795, 0x2797},   {0x2B1B, 0x2B1C},   {0x2B50, 0x2B50},
        {0x2E80, 0x303E},   {0x3041, 0x4DBF},   {0x4E00, 0xA4C6},   {0xA960, 0xA97C},   {0xAC00, 0xD7A3},
        {0xF900, 0xFAFF},   {0xFE10, 0xFE19},   {0xFE30, 0xFE6B},   {0xFF01, 0xFF60},   {0xFFE0, 0xFFE6},
        {0x1F300, 0x1F64F}, {0x1F680, 0x1F6FC}, {0x1F7E0, 0x1F7EB}, {0x1F90C, 0x1FAFF}, {0x20000, 0x3FFFD},
    };
    return std::ranges::any_of(wide, [=](auto range) { return character >= range.first && character <= range.second; })
               ? 2
               : 1;
}

QString shortened(const QString &note)
{
    if (cli::columnsOf(note) <= NOTE_COLUMNS)
        return note;
    QString text;
    int columns = 0;
    for (const char32_t character : note.toUcs4()) {
        columns += columnsOf(character);
        if (columns > NOTE_COLUMNS)
            break;
        text += QString::fromUcs4(&character, 1);
    }
    return text + u"..."_s;
}

// For example 2026-12-30 18:05
QString timeText(const Backup &backup)
{
    return backup.created.left(16).replace(u'T', u' ');
}

class Commands
{
public:
    Commands(const cloud::Outside &outside, const cli::Terminal &terminal, const std::stop_token &stop)
        : m_outside(outside)
        , m_terminal(terminal)
        , m_session(outside.server)
        , m_isSignedIn(m_session.load())
        , m_api(m_session, stop)
    {
    }

    int auth()
    {
        if (m_isSignedIn) {
            print(u"Already signed in as %1. Use `yasbc cloud logout` to switch."_s.arg(m_session.credentials().email));
            return 0;
        }
        try {
            cloud::signIn(m_api, [this](const cloud::SignInCode &code) {
                print(u"\n  Your code: %1\n  Approve it at: %2\n"_s.arg(code.text, code.url));
                m_outside.open(code.url);
                print(u"Waiting for you to approve in the browser. Ctrl-C to cancel."_s);
            });
        } catch (const cloud::ApiError &error) {
            if (error.code == "expired_token"_L1)
                throw Failure{u"That code expired. Run `yasbc cloud auth` again when you are ready."_s};
            throw;
        }
        print(u"Signed in as %1."_s.arg(m_session.credentials().email));
        return 0;
    }

    int logout()
    {
        // Sign out on this PC first, because the server may not answer
        const cloud::Credentials credentials = m_session.credentials();
        m_session.signOut();
        print(u"Signed out."_s);
        if (!m_isSignedIn)
            return 0;
        try {
            m_api.signOut(credentials);
        } catch (const cloud::ApiError &error) {
            // If the session had already expired on the server, there is nothing to report
            if (!error.isSignedOut()) {
                print(u"Could not reach YASB Cloud, so this device may still be listed. Remove it on the website."_s);
            }
        }
        return 0;
    }

    int status()
    {
        const cloud::Account account = m_api.account();
        print(u"Signed in as  %1"_s.arg(account.email));
        print(u"Plan          %1"_s.arg(account.plan.isEmpty() ? u"none"_s
                                                               : u"%1 (%2)"_s.arg(account.plan, account.status)));
        print(u"Storage       %1 of %2"_s.arg(
            cloud::sizeText(account.storage),
            account.mostStorage == cloud::UNLIMITED ? u"unlimited"_s : cloud::sizeText(account.mostStorage)));
        print(u"Backups       %1"_s.arg(account.backups));
        return 0;
    }

    int list(const QString &search, int page)
    {
        const int offset = (page - 1) * PAGE;
        const cloud::BackupPage found = m_api.backups(offset, search);
        const int pages = qMax(1, (found.total + PAGE - 1) / PAGE);
        if (found.backups.isEmpty()) {
            if (found.total > 0) {
                print(u"Page %1 does not exist. There %2 %3, ending at page %4."_s.arg(page)
                          .arg(found.total == 1 ? u"is"_s : u"are"_s)
                          .arg(found.total)
                          .arg(pages));
            } else if (!search.isEmpty()) {
                print(u"No backup matches '%1'."_s.arg(search));
            } else {
                print(u"You have no backups yet. Run `yasbc cloud backup`."_s);
            }
            return 0;
        }
        const auto row = [this](const QString &id, const QString &when, const QString &size, const QString &shared,
                                const QString &note) {
            print(u"%1  %2  %3  %4  %5"_s
                      .arg(id.left(SHORT_ID).leftJustified(SHORT_ID), when.leftJustified(16), size.rightJustified(8),
                           shared.leftJustified(6), note)
                      .trimmed());
        };
        row(u"ID"_s, u"WHEN"_s, u"SIZE"_s, u"PUBLIC"_s, u"NOTE"_s);
        for (const Backup &backup : found.backups) {
            row(backup.id, timeText(backup), cloud::sizeText(backup.size),
                backup.shareUrl.isEmpty() ? QString() : u"*"_s, shortened(backup.note));
        }
        if (pages > 1) {
            print(u"\nPage %1 of %2  -  %3-%4 of %5"_s.arg(page)
                      .arg(pages)
                      .arg(offset + 1)
                      .arg(offset + found.backups.size())
                      .arg(found.total));
        }
        return 0;
    }

    int backup(const QString &note)
    {
        const cloud::Account account = m_api.account();
        if (!account.canWrite)
            throw Failure{u"An active subscription is required to create backups."_s};
        cloud::backUp(m_api, note, account.mostPerBackup, m_terminal.print);
        print(u"Backed up."_s);
        return 0;
    }

    int restore(const QString &id, bool isSure)
    {
        const Backup backup = find(id);
        print(u"Restore %1 '%2'?"_s.arg(timeText(backup), backup.note));
        print(u"YASB will stop and your configuration folder will be replaced by this backup."_s);
        print(u"Anything added since is removed. A copy of the current one is saved first."_s);
        if (!isSure && !confirm()) {
            print(u"Nothing was changed."_s);
            return 1;
        }
        const cloud::Restored restored = cloud::restore(m_api, backup.id, m_outside.bar, m_terminal.print);
        print(u"Restored %1 files."_s.arg(restored.files));
        if (!restored.barRuns)
            print(u"YASB did not restart. Start it with `yasbc start`."_s);
        return 0;
    }

    int save(const QString &id, const QString &folder)
    {
        const Backup backup = find(id);
        const QString target = folder == "~"_L1 || folder.startsWith("~/"_L1) || folder.startsWith("~\\"_L1)
                                   ? QDir::homePath() + folder.sliced(1)
                                   : folder;
        print(u"Saved to %1"_s.arg(
            cloud::saveCopy(m_api, backup, QDir::cleanPath(QDir().absoluteFilePath(target)), m_terminal.print)));
        return 0;
    }

    int remove(const QString &id, bool isSure)
    {
        const Backup backup = find(id);
        print(u"Delete %1 '%2'?"_s.arg(timeText(backup), backup.note));
        print(u"This removes it from YASB Cloud for good. Your configuration is not touched."_s);
        if (!backup.shareUrl.isEmpty())
            print(u"Its public link stops working too."_s);
        if (!isSure && !confirm()) {
            print(u"Nothing was deleted."_s);
            return 1;
        }
        m_api.remove(backup.id);
        print(u"Deleted."_s);
        return 0;
    }

    int share(const QString &id)
    {
        const Backup backup = find(id);
        if (!backup.shareUrl.isEmpty()) {
            print(backup.shareUrl);
            return 0;
        }
        print(u"Anyone with this link can download this backup, including any\n"
              "API keys or tokens your configuration contains."_s);
        const QString url = m_api.share(backup.id);
        if (url.isEmpty())
            throw Failure{u"The backup was shared, but the server did not return its link."_s};
        print(url);
        return 0;
    }

    int unshare(const QString &id)
    {
        const Backup backup = find(id);
        if (backup.shareUrl.isEmpty()) {
            print(u"That backup is not shared."_s);
            return 0;
        }
        m_api.unshare(backup.id);
        print(u"Stopped sharing. That link no longer works."_s);
        return 0;
    }

    void checkSignedIn() const
    {
        if (!m_isSignedIn)
            throw Failure{u"Not signed in. Run `yasbc cloud auth` first."_s};
    }

private:
    void print(const QString &text) const { m_terminal.print(text); }

    bool confirm() const
    {
        const QString answer = m_terminal.ask(u"Continue? [y/N] "_s).toLower();
        return answer == "y"_L1 || answer == "yes"_L1;
    }

    Backup find(const QString &id)
    {
        if (id == "latest"_L1) {
            const cloud::BackupPage page = m_api.backups();
            if (page.backups.isEmpty())
                throw Failure{u"You have no backups yet."_s};
            return page.backups.first();
        }
        static const QRegularExpression valid(u"^[0-9a-f]{12,32}\\z"_s);
        if (!valid.match(id).hasMatch())
            throw Failure{u"'%1' is not a backup id. Run `yasbc cloud list` and copy one, or use `latest`."_s.arg(id)};
        return m_api.backup(id);
    }

    const cloud::Outside &m_outside;
    const cli::Terminal &m_terminal;
    cloud::Session m_session;
    const bool m_isSignedIn;
    cloud::Api m_api;
};

int runCommand(const cli::Parsed &parsed, Commands &commands, const cli::Terminal &terminal)
{
    const QString action = parsed.path.value(1), id = parsed.value(u"backup"_s);
    const bool isSure = parsed.has(u"--yes"_s);
    if (action == "auth"_L1)
        return commands.auth();
    if (action == "logout"_L1)
        return commands.logout();
    int page = 1;
    if (parsed.has(u"--page"_s)) {
        bool isNumber = false;
        page = qMax(1, parsed.value(u"--page"_s).toInt(&isNumber));
        if (!isNumber) {
            terminal.print(u"--page needs a whole number, not '%1'."_s.arg(parsed.value(u"--page"_s)));
            return 2;
        }
    }
    commands.checkSignedIn();
    if (action == "status"_L1)
        return commands.status();
    if (action == "list"_L1)
        return commands.list(parsed.value(u"--search"_s), page);
    if (action == "backup"_L1)
        return commands.backup(parsed.value(u"--note"_s));
    if (action == "restore"_L1)
        return commands.restore(id, isSure);
    if (action == "save"_L1)
        return commands.save(id, parsed.value(u"folder"_s));
    if (action == "delete"_L1)
        return commands.remove(id, isSure);
    if (action == "share"_L1)
        return commands.share(id);
    return commands.unshare(id);
}

} // namespace

int cli::columnsOf(const QString &text)
{
    int columns = 0;
    for (const char32_t character : text.toUcs4())
        columns += ::columnsOf(character);
    return columns;
}

int cli::runCloud(const Parsed &parsed)
{
    cloud::startLog(u"cloud-cli.log"_s, false);
    http::useWindowsTls();
    return runCloud(parsed, {}, {console::print, console::ask, console::isColored()}, console::stopOnInterrupt());
}

int cli::runCloud(const Parsed &parsed, const cloud::Outside &outside, const Terminal &terminal,
                  const std::stop_token &stop)
{
    try {
        Commands commands(outside, terminal, stop);
        return runCommand(parsed, commands, terminal);
    } catch (const background::Cancelled &) {
        terminal.print(u"\nCancelled."_s);
    } catch (const Failure &failure) {
        terminal.print(failure.text);
    }
    return 1;
}
