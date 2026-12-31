# GitHub

`import Yasb`

GitHub notifications (issues, pull requests, discussions, releases and checks), fetched every `updateInterval`,
with functions to mark them read and to sign in, and your GitHub profile with the contributions of the last year for
widgets that set `showProfile`. All GitHubNotifications objects share one fetch, so the widget shows
the same notifications on every bar, and one read on one bar is read on all of them. `onlyUnread` and
`reasonFilters` stay each object's own.

Uses `token` if set. Otherwise uses the token from YASB's browser sign-in (`signIn()`), saved in
`%LOCALAPPDATA%\YASB\services\github\token`, encrypted so only your Windows account can read it, and shared by all
GitHubNotifications objects without a `token`.

## GitHubNotifications

### Properties

#### token : string

GitHub personal access token that can read notifications, for example from `.env` with
`Environment.value("GITHUB_TOKEN")`. Empty to use the sign-in token.

Default: `""`

#### updateInterval : int

Milliseconds between fetches, 60000 to 3600000.

Default: `300000`

#### maxNotifications : int

Number of notifications to fetch, 1 to 100.

Default: `50`

#### onlyUnread : bool

When `true`, `notifications` lists only unread notifications.

Default: `false`

#### reasonFilters : list&lt;string&gt;

Only notifications with these GitHub reasons, any case, such as `["mention", "review_requested"]`. Empty means
all.

Default: `[]`

#### showCommentCount : bool

When `true`, fetches each notification's comment count for `comment_count` and `details`.

Default: `true`

#### showProfile : bool

When `true`, `profile` is fetched too, after the notifications. One object that sets it is enough.

Default: `false`

#### notifications : list `read-only`

Notifications that pass `reasonFilters` and `onlyUnread`, in the order GitHub sends them. Each is an object:

- `id` : string, notification id. Used by `markRead()` and `openNotification()`.
- `repository` : string, such as `"amnweb/yasb"`.
- `title` : string, title of the issue, pull request or release.
- `type` : string, subject type: `Issue`, `PullRequest`, `Discussion`, `Release`, `CheckSuite` and others.
- `url` : string, github.com page it opens.
- `unread` : bool, `true` when unread.
- `reason` : string, why you got it, such as `mention`.
- `updated_at` : string, last change time, as GitHub sends it.
- `comment_count` : int, number of comments. `null` without `showCommentCount` or when GitHub doesn't say.
- `statusKey` : string, state: `issue-open`, `issue-closed`, `pr-open`, `pr-draft`, `pr-merged`, `pr-closed`,
  `discussion`, `discussion-answered`, `release`, `checks`, or `unknown`. `issue` or `pr` when GitHub doesn't tell the
  state, such as for a private repository.
- `statusLabel` : string, the state in words, such as `"Merged pull request"`.
- `details` : string, repository, reason and comment count in one line, such as
  `"amnweb/yasb · Mentioned · 3 comments"`.

#### unreadCount : int `read-only`

Number of unread notifications that pass `reasonFilters`, regardless of `onlyUnread`.

#### profile : object `read-only`

Profile of the signed-in account, or of the one `token` belongs to. An empty object until it's fetched, which needs
`showProfile`. The sign-in token is enough for it. A failed fetch keeps the last profile and goes to the log, not to
`error`.

- `login` : string, account name, such as `"octocat"`.
- `name` : string, display name, or `login` without one.
- `bio` : string, text under the name on the GitHub page. `""` without one.
- `avatarUrl` : string, picture. Add `&s=96` for one of 96 pixels.
- `url` : string, github.com page of the account.
- `followers` : int, number of followers.
- `repositories` : int, number of public repositories the account owns.
- `contributions` : int, contributions in the last year, as on the GitHub page.
- `pullRequests` : int, pull requests opened in the last year.
- `days` : list, every day of that year, oldest first. Each is an object:
  - `date` : string, such as `"2026-10-29"`.
  - `count` : int, contributions on that day.
  - `level` : int, GitHub's shade for that day, `0` (none) to `4` (most).

#### loading : bool `read-only`

`true` while fetching.

#### error : string `read-only`

Error from the last fetch or sign-in, such as `"Could not connect to GitHub."`. `""` when none.

#### needsSignIn : bool `read-only`

`true` when there is no token, or GitHub rejected the sign-in token.

#### authBusy : bool `read-only`

`true` while `signIn()` waits for the user to approve YASB on GitHub.

#### authCode : string `read-only`

Code to enter on GitHub's page during sign-in. `""` otherwise.

### Functions

#### refresh()

Fetches notifications now.

#### markRead(id: string)

Marks the notification read, in YASB and on GitHub.

#### markAllRead()

Marks all notifications read. With `reasonFilters`, only those that pass the filter.

#### openNotification(id: string)

Opens the notification in the browser and marks it read.

#### signIn()

Starts the GitHub device sign-in. `authBusy` becomes `true` and `authCode` holds the code to enter on GitHub's page
(open it with `openSignInPage()`). After approval, the token is saved and notifications are fetched. On failure,
`error` is set.

#### cancelSignIn()

Cancels a waiting sign-in.

#### openSignInPage()

Opens GitHub's page where `authCode` is entered.

#### copyCode()

Copies `authCode` to the clipboard.

## Used by

YASB's own GitHub widget, listed in [Widgets](./Widgets).
