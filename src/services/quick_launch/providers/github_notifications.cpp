#include "services/github/github_account.h"
#include "services/github/github_api.h"
#include "services/github/github_sign_in.h"
#include "services/quick_launch/providers/providers.h"
#include "services/quick_launch/result_text.h"
#include "win/shell/shell.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QRegularExpression>

namespace {

// In milliseconds
constexpr qint64 FRESH = 60'000;
constexpr int COUNT = 100;

SearchResult hint(const QString &title, const QString &description = {})
{
    return {.title = title, .description = description, .icon = quickLaunchIcon(u"github"_s)};
}

SearchResult loading(const QString &title, const QString &description = {})
{
    SearchResult result = hint(title, description);
    result.isLoading = true;
    return result;
}

SearchResult rowOf(const GitHubNotification &notification)
{
    static const QHash<QString, QString> icons{{u"unknown"_s, u"github"_s},
                                               {u"checks"_s, u"github-checksuite"_s},
                                               {u"discussion-answered"_s, u"github-discussion"_s}};
    static const QRegularExpression number(u"/(\\d+)/?$"_s);
    const QString key = notification.status().key;
    QStringList parts{notification.details()};
    if (const auto match = number.match(notification.url); match.hasMatch())
        parts.prepend(u'#' + match.captured(1));
    if (const QDateTime updated = QDateTime::fromString(notification.updatedAt, Qt::ISODate); updated.isValid())
        parts.append(timeAgo(updated));
    SearchResult result{
        .title = u"%1: %2"_s.arg(notification.type, notification.title),
        .description = parts.join(u" · "_s),
        .icon = quickLaunchIcon(icons.value(key, u"github-"_s + key)),
        .data = {{u"id"_s, notification.id}, {u"url"_s, notification.url}, {u"unread"_s, notification.unread}}};
    if (!notification.url.isEmpty())
        result.actions.append({u"copy_url"_s, u"Copy URL"_s});
    if (notification.unread)
        result.actions.append({u"mark_read"_s, u"Mark as read"_s});
    result.actions.append({.id = u"mark_all_read"_s, .label = u"Mark all as read"_s, .separatorBefore = true});
    result.actions.append({u"refresh"_s, u"Refresh"_s});
    return result;
}

class GithubNotifications : public Provider
{
public:
    explicit GithubNotifications(const ProviderSettings &settings)
        : Provider(settings)
        , m_signIn(new GitHubSignIn)
    {
        // The sign-in lives on the GUI thread and sends its progress to the search thread
        m_signIn->moveToThread(QCoreApplication::instance()->thread());
        connect(m_signIn, &GitHubSignIn::changed, m_signIn, [this_ = QPointer(this), signIn = m_signIn] {
            const Progress progress{signIn->isBusy(), signIn->code(), signIn->page().toString()};
            onSearchThread([this_, progress] {
                if (!this_)
                    return;
                this_->m_progress = progress;
                emit this_->changed();
            });
        });
        connect(m_signIn, &GitHubSignIn::succeeded, m_signIn,
                [](const QString &token) { GitHubAccount::instance().setToken(token); });
        connect(m_signIn, &GitHubSignIn::failed, this, [this](const QString &error) {
            m_signInError = error;
            emit changed();
        });
        onGuiThread([this_ = QPointer(this)](QObject *) {
            QObject::connect(&github::Reads::instance(), &github::Reads::marked, this_, &GithubNotifications::setRead);
        });
    }

    ~GithubNotifications() override { m_signIn->deleteLater(); }

    QList<SearchResult> search(const QString &text, const Cancelled &) override
    {
        const auto [token, isSignIn] = findToken();
        if (token.isEmpty() || m_progress.isBusy)
            return signInRows();
        if (token != m_token || (m_loaded.isValid() && m_loaded.elapsed() > FRESH))
            forget();
        m_token = token;
        if (!m_loaded.isValid()) {
            load();
            return {loading(u"Fetching notifications..."_s, u"Loading from GitHub"_s)};
        }
        if (m_answer.rejected && isSignIn) {
            m_signInError = u"GitHub signed YASB out. Sign in again."_s;
            return signInRows();
        }
        if (!m_answer.error.isEmpty())
            return {hint(u"Failed to fetch notifications"_s, m_answer.error)};
        QList<SearchResult> unread, read;
        for (const GitHubNotification &notification : std::as_const(m_answer.notifications)) {
            const bool found = std::ranges::any_of(
                std::array{notification.title, notification.repository, notification.type, notification.reason},
                [&](const QString &part) { return part.contains(text, Qt::CaseInsensitive); });
            if (found)
                (notification.unread ? unread : read).append(rowOf(notification));
        }
        if (unread.isEmpty() && read.isEmpty())
            return {hint(u"No notifications"_s,
                         text.isEmpty() ? u"You're all caught up!"_s : u"Try a different search term"_s)};
        if (!unread.isEmpty()) {
            unread.prepend({.title = u"Unread"_s, .isSeparator = true});
            if (!read.isEmpty())
                read.prepend({.title = u"Read"_s, .isSeparator = true});
        }
        return unread + read;
    }

    Outcome open(const SearchResult &result) override
    {
        const QString action = result.data[u"action"_s].toString();
        if (action == u"sign_in") {
            m_signInError.clear();
            QMetaObject::invokeMethod(m_signIn, &GitHubSignIn::start);
            return Stay;
        }
        if (action == u"cancel_sign_in") {
            QMetaObject::invokeMethod(m_signIn, &GitHubSignIn::cancel);
            return Stay;
        }
        if (action == u"enter_code") {
            copy(m_progress.code);
            win::shellOpen(m_progress.page);
            return Stay;
        }
        const QString url = result.data[u"url"_s].toString();
        if (!github::isPage(QUrl(url)))
            return Stay;
        win::shellOpen(url);
        if (result.data[u"unread"_s].toBool())
            markRead(result.data[u"id"_s].toString());
        return Close;
    }

    Outcome runAction(const QString &action, const SearchResult &result) override
    {
        if (action == u"copy_url") {
            copy(result.data[u"url"_s].toString());
            return Stay;
        }
        if (action == u"mark_read")
            markRead(result.data[u"id"_s].toString());
        else if (action == u"mark_all_read")
            onGuiThread([token = m_token](QObject *) { github::markAllRead(token); });
        else
            forget();
        return action == u"refresh" ? Refresh : Stay;
    }

    // After an error, start again when the popup is opened the next time
    void popupClosed() override
    {
        if (!m_answer.error.isEmpty())
            forget();
    }

private:
    struct Progress
    {
        bool isBusy = false;
        // The code the user has to enter on the website
        QString code;
        QString page;
    };

    // Returns the token and whether it comes from the sign-in
    std::pair<QString, bool> findToken() const
    {
        QString token = option(u"token"_s, u"env"_s).trimmed();
        if (token == u"env")
            token = qEnvironmentVariable("YASB_GITHUB_TOKEN");
        if (!token.isEmpty())
            return {token, false};
        return {background::ask([] { return GitHubAccount::instance().token(); }), true};
    }

    QList<SearchResult> signInRows() const
    {
        const auto row = [](const QString &title, const QString &description, const QString &action) {
            SearchResult result = hint(title, description);
            result.data[u"action"_s] = action;
            return result;
        };
        if (!m_progress.isBusy)
            return {
                row(u"Sign in to GitHub"_s,
                    m_signInError.isEmpty() ? u"Authorize YASB with a code on GitHub"_s : m_signInError.simplified(),
                    u"sign_in"_s)};
        if (m_progress.code.isEmpty())
            return {loading(u"Connecting to GitHub..."_s)};
        return {row(u"Enter %1 on GitHub"_s.arg(m_progress.code),
                    u"Copies the code and opens GitHub, then this list updates on its own"_s, u"enter_code"_s),
                row(u"Cancel sign-in"_s, {}, u"cancel_sign_in"_s)};
    }

    void forget()
    {
        m_answer = {};
        m_loaded.invalidate();
        // Ignore responses to requests with the old token
        ++m_request;
        m_loading = false;
    }

    void load()
    {
        if (std::exchange(m_loading, true))
            return;
        onGuiThread([this_ = QPointer(this), token = m_token, request = m_request](QObject *owner) {
            github::fetchNotifications(owner, token, COUNT, false, [this_, request](const github::Answer &answer) {
                onSearchThread([this_, request, answer] {
                    if (!this_ || request != this_->m_request)
                        return;
                    this_->m_loading = false;
                    this_->m_answer = answer;
                    this_->m_loaded.start();
                    emit this_->changed();
                });
            });
        });
    }

    void markRead(const QString &id) const
    {
        onGuiThread([token = m_token, id](QObject *) { github::markRead(token, id); });
    }

    // Called by this provider and by the GitHub widget
    void setRead(const QString &token, const QString &id)
    {
        if (token != m_token)
            return;
        for (GitHubNotification &notification : m_answer.notifications) {
            if (id.isEmpty() || notification.id == id)
                notification.unread = false;
        }
        emit changed();
    }

    GitHubSignIn *const m_signIn;
    Progress m_progress;
    QString m_signInError;
    // The token that was used to load m_answer
    QString m_token;
    github::Answer m_answer;
    // The time since m_answer was loaded
    QElapsedTimer m_loaded;
    bool m_loading = false;
    int m_request = 0;
};

} // namespace

Provider *makeGithubNotifications(const ProviderSettings &settings)
{
    return new GithubNotifications(settings);
}
