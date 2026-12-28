# pyright: reportPrivateUsage=false

import contextlib
import gzip
import io
import json
import threading
import urllib.error
import urllib.request
from collections.abc import Callable, Iterator
from email.message import Message
from pathlib import Path
from typing import Any

import pytest
from PyQt6.QtCore import QCoreApplication, QEvent, QMetaObject, QThread, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlError, QQmlProperty
from PyQt6.QtQuick import QQuickItem, QQuickWindow
from PyQt6.QtSvg import QSvgRenderer

from core.qml_types import register_qml_types
from core.services.github import auth
from core.services.github.api import GitHubDataManager
from core.services.github.notifications import GitHubNotifications, notification_details, notification_status
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

# The token the widget is set to in most tests
TOKEN = "configured-token"

SAMPLE: list[dict[str, Any]] = [
    {
        "id": "1",
        "type": "PullRequest",
        "title": "Fix popup behavior",
        "repository": "owner/repo",
        "url": "https://github.com/owner/repo/pull/1",
        "unread": True,
        "reason": "review_requested",
        "updated_at": "2026-10-29T08:00:00Z",
        "comment_count": None,
        "pull_request_state": "closed",
        "pull_request_is_merged": True,
    },
    {
        "id": "2",
        "type": "Issue",
        "title": "Crash on start",
        "repository": "owner/repo",
        "url": "https://github.com/owner/repo/issues/2",
        "unread": True,
        "reason": "mention",
        "updated_at": "2026-10-29T07:00:00Z",
        "comment_count": 3,
        "issue_state": "open",
    },
]

PROFILE: dict[str, Any] = {
    "login": "octocat",
    "name": "The Octocat",
    "bio": "How people build software.",
    "avatarUrl": "https://avatars.githubusercontent.com/u/583231?v=4",
    "url": "https://github.com/octocat",
    "followers": 12,
    "repositories": 3,
    "contributions": 5,
    "pullRequests": 2,
    "days": [{"date": "2026-10-28", "count": 0, "level": 0}, {"date": "2026-10-29", "count": 5, "level": 2}],
}

# GitHubDataManager._get_all_notifications: token, only unread, maximum, reason filters, comment count
type Fetch = Callable[..., list[dict[str, Any]]]


def until(condition: Callable[[], Any]) -> None:
    for _ in range(100):
        if condition():
            return
        wait(10)
    assert condition()


def sample(*_args: Any) -> list[dict[str, Any]]:
    return [dict(item) for item in SAMPLE]


def empty(*_args: Any) -> list[dict[str, Any]]:
    return []


def rejected(*_args: Any) -> list[dict[str, Any]]:
    raise urllib.error.HTTPError("https://api.github.com/notifications", 401, "Unauthorized", Message(), None)


class GitHub:
    def __init__(self, monkeypatch: pytest.MonkeyPatch) -> None:
        self.monkeypatch = monkeypatch
        self.tokens: list[str] = []
        self.read: list[tuple[str, str | None]] = []
        self.all_read: list[str] = []
        self.fetch: Fetch = sample
        self.profile_tokens: list[str] = []
        self.fetch_profile: Callable[[str], dict[str, Any]] = lambda _token: dict(PROFILE)
        # GitHub itself is left out; the manager's shared data and callbacks are real
        monkeypatch.setattr(GitHubDataManager, "_get_all_notifications", staticmethod(self._fetch))
        monkeypatch.setattr(GitHubDataManager, "_get_profile", staticmethod(self._fetch_profile))
        monkeypatch.setattr(urllib.request, "urlopen", self._send)

    def _fetch(self, token: str, *args: Any) -> list[dict[str, Any]]:
        self.tokens.append(token)
        return self.fetch(token, *args)

    def _fetch_profile(self, token: str) -> dict[str, Any]:
        self.profile_tokens.append(token)
        return self.fetch_profile(token)

    def _send(self, request: urllib.request.Request, timeout: float) -> contextlib.nullcontext[None]:
        """Marking read: a PATCH of one thread, or a PUT of them all."""
        token = str(request.get_header("Authorization", "")).removeprefix("token ")
        if request.get_method() == "PATCH":
            self.read.append((request.full_url.rsplit("/", 1)[-1], token))
        else:
            self.all_read.append(token)
        return contextlib.nullcontext()


@pytest.fixture
def github(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch) -> Iterator[GitHub]:
    monkeypatch.setattr(auth, "get_saved_token", lambda: "")
    # Each test starts with a manager no earlier test set up
    fresh: dict[str, Any] = {
        "_shared_data": [],
        "_callbacks": [],
        "_timer": None,
        "_token": None,
        "_only_unread": True,
        "_max_notification": 50,
        "_reason_filters": None,
        "_show_comment_count": False,
        "_fetch_running": False,
        "_request": 0,
        "_error": "",
        "_rejected": False,
        "_profile_request": 0,
        "_profile": {},
    }
    for name, value in fresh.items():
        monkeypatch.setattr(GitHubDataManager, name, value)
    yield GitHub(monkeypatch)
    GitHubDataManager.stop()


@pytest.fixture
def service(github: GitHub) -> Iterator[GitHubNotifications]:
    service = GitHubNotifications()
    service.setProperty("token", TOKEN)
    yield service
    service.deleteLater()
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)


def applied(service: GitHubNotifications) -> Callable[[], bool]:
    return lambda: not service._fetch_timer.isActive()


def settled(service: GitHubNotifications) -> Callable[[], bool]:
    return lambda: applied(service)() and not service.property("loading")


@pytest.mark.parametrize(
    ("item", "key"),
    [
        ({"type": "Issue", "issue_state": "open"}, "issue-open"),
        ({"type": "Issue", "issue_state": "closed"}, "issue-closed"),
        ({"type": "PullRequest", "pull_request_state": "open"}, "pr-open"),
        ({"type": "PullRequest", "pull_request_state": "closed"}, "pr-closed"),
        ({"type": "PullRequest", "pull_request_state": "closed", "pull_request_is_merged": True}, "pr-merged"),
        ({"type": "PullRequest", "pull_request_state": "open", "pull_request_is_draft": True}, "pr-draft"),
        ({"type": "Discussion", "discussion_is_answered": True}, "discussion-answered"),
        ({"type": "Discussion", "discussion_is_answered": False}, "discussion"),
        ({"type": "Release"}, "release"),
        ({"type": "CheckSuite"}, "checks"),
        ({"type": "Issue"}, "unknown"),
        ({"type": "PullRequest"}, "unknown"),
        ({"type": "Discussion"}, "unknown"),
    ],
)
def test_notification_status_and_icon(item: dict[str, Any], key: str, qapp: QGuiApplication):
    assert notification_status(item)[0] == key
    assert QSvgRenderer(str(BUILTIN_WIDGETS_DIR / "Github" / "icons" / f"{key}.svg")).isValid()


@pytest.mark.parametrize(
    ("count", "suffix"),
    [
        (None, ""),
        ("undefined", ""),
        (True, ""),
        (-1, ""),
        (0, " · 0 comments"),
        (1, " · 1 comment"),
        (3, " · 3 comments"),
    ],
)
def test_optional_comment_count_is_only_shown_when_valid(count: Any, suffix: str):
    assert notification_details({**SAMPLE[0], "comment_count": count}) == "owner/repo · Review requested" + suffix


def test_notifications_arrive_on_the_gui_thread(github: GitHub, qapp: QGuiApplication):
    threads: list[QThread | None] = []
    service = GitHubNotifications()
    service.setProperty("token", TOKEN)
    service.dataChanged.connect(lambda: threads.append(QThread.currentThread()))
    until(settled(service))
    assert [item["id"] for item in service.property("notifications")] == ["1", "2"]
    assert service.property("unreadCount") == 2 and service.property("error") == ""
    assert threads and all(thread == qapp.thread() for thread in threads)
    service.deleteLater()


def test_a_failed_refresh_keeps_the_notifications(github: GitHub, service: GitHubNotifications):
    until(settled(service))

    def offline(*_args: Any) -> list[dict[str, Any]]:
        raise urllib.error.URLError("offline")

    github.fetch = offline
    service.refresh()
    until(settled(service))
    assert len(service.property("notifications")) == 2
    assert service.property("error") == "Could not connect to GitHub."
    github.fetch = empty
    service.refresh()
    until(settled(service))
    assert service.property("notifications") == [] and service.property("error") == ""


def test_a_slow_fetch_for_an_old_token_is_dropped(github: GitHub, service: GitHubNotifications):
    started, release = threading.Event(), threading.Event()

    def fetch(token: str, *_args: Any) -> list[dict[str, Any]]:
        if token == "old-token":
            started.set()
            release.wait(2)
        return [{**SAMPLE[0], "id": token}]

    until(settled(service))
    github.fetch = fetch
    service.setProperty("token", "old-token")
    until(started.is_set)
    service.setProperty("token", "new-token")
    until(lambda: github.tokens[-1] == "new-token")
    release.set()
    until(settled(service))
    wait(50)
    assert [item["id"] for item in service.property("notifications")] == ["new-token"]


def test_a_rejected_configured_token_asks_to_update_it(github: GitHub, service: GitHubNotifications):
    github.fetch = rejected
    until(settled(service))
    assert service.property("error") == "GitHub rejected the token. Update or remove it."
    assert not service.property("needsSignIn")


def test_a_rejected_sign_in_asks_to_sign_in_again(github: GitHub, monkeypatch: pytest.MonkeyPatch):
    monkeypatch.setattr(auth, "get_saved_token", lambda: "saved-token")
    github.fetch = rejected
    service = GitHubNotifications()
    until(settled(service))
    assert service.property("needsSignIn") and service.property("error") == "GitHub signed YASB out. Sign in again."
    service.deleteLater()


def test_no_token_asks_to_sign_in_without_fetching(github: GitHub):
    service = GitHubNotifications()
    until(applied(service))
    assert service.property("needsSignIn") and not service.property("loading") and github.tokens == []
    service.deleteLater()


@pytest.mark.parametrize(
    ("setting", "expected"),
    [
        ("", "saved-token"),
        ("  ", "saved-token"),
        ("config-token", "config-token"),
    ],
)
def test_a_set_token_comes_before_the_sign_in(
    github: GitHub, monkeypatch: pytest.MonkeyPatch, setting: str, expected: str
):
    monkeypatch.setattr(auth, "get_saved_token", lambda: "saved-token")
    service = GitHubNotifications()
    service.setProperty("token", setting)
    until(settled(service))
    assert github.tokens == [expected]
    service.deleteLater()


def test_marking_read_updates_the_filtered_view(github: GitHub, service: GitHubNotifications):
    service.setProperty("onlyUnread", True)
    until(settled(service))
    service.markRead("1")
    assert [item["id"] for item in service.property("notifications")] == ["2"]
    assert service.property("unreadCount") == 1
    # GitHub is told in the background
    until(lambda: github.read == [("1", TOKEN)])
    service.setProperty("onlyUnread", False)
    assert [item["unread"] for item in service.property("notifications")] == [False, True]


def test_mark_all_read_marks_everything_without_filters(github: GitHub, service: GitHubNotifications):
    until(settled(service))
    service.markAllRead()
    assert service.property("unreadCount") == 0
    until(lambda: github.all_read == [TOKEN])
    assert github.read == []


def test_mark_all_read_with_reason_filters_leaves_hidden_notifications_unread(
    github: GitHub, service: GitHubNotifications
):
    service.setProperty("reasonFilters", ["mention"])
    until(settled(service))
    service.markAllRead()
    until(lambda: github.read == [("2", TOKEN)])
    assert github.all_read == []
    service.setProperty("reasonFilters", [])
    assert [item["unread"] for item in service.property("notifications")] == [True, False]


def test_every_bar_shares_one_fetch_and_what_is_read(github: GitHub):
    first, second = GitHubNotifications(), GitHubNotifications()
    first.setProperty("token", TOKEN)
    second.setProperty("token", TOKEN)
    # Filters stay each bar's own
    second.setProperty("onlyUnread", True)
    until(lambda: settled(first)() and settled(second)())
    assert github.tokens == [TOKEN]
    first.markRead("1")
    assert [item["id"] for item in second.property("notifications")] == ["2"]
    second.markAllRead()
    assert first.property("unreadCount") == 0 and second.property("notifications") == []
    until(lambda: github.read == [("1", TOKEN)] and github.all_read == [TOKEN])
    first.deleteLater()
    second.deleteLater()
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)
    # The timer stops with the last bar
    assert GitHubDataManager._timer is None


def test_only_widgets_with_show_profile_fetch_the_profile(github: GitHub):
    widgets = [GitHubNotifications() for _ in range(4)]
    for widget, wanted in zip(widgets, (False, True, False, True), strict=True):
        widget.setProperty("token", TOKEN)
        widget.setProperty("showProfile", wanted)
    until(lambda: all(widget.property("profile") == PROFILE for widget in widgets))
    assert github.profile_tokens == [TOKEN]
    GitHubDataManager.refresh()
    until(lambda: len(github.profile_tokens) == 2)
    widgets[0].markRead("1")
    wait(50)
    assert len(github.profile_tokens) == 2

    for widget in widgets:
        widget.setProperty("showProfile", False)
    fetched = len(github.tokens)
    GitHubDataManager.refresh()
    until(lambda: len(github.tokens) == fetched + 1 and settled(widgets[0])())
    wait(50)
    assert len(github.profile_tokens) == 2
    widgets[2].setProperty("showProfile", True)
    until(lambda: len(github.profile_tokens) == 3)
    assert len(github.tokens) == fetched + 1
    for widget in widgets:
        widget.deleteLater()


def test_the_profile_of_an_old_token_is_dropped(github: GitHub, service: GitHubNotifications):
    release = threading.Event()

    def fetch_profile(token: str) -> dict[str, Any]:
        if token == TOKEN:
            release.wait(5)
        return {**PROFILE, "login": token}

    github.fetch_profile = fetch_profile
    service.setProperty("showProfile", True)
    until(lambda: github.profile_tokens == [TOKEN])
    service.setProperty("token", "new-token")
    until(lambda: service.property("profile") != {})
    release.set()
    wait(50)
    assert service.property("profile")["login"] == "new-token"


def test_the_notifications_dont_wait_for_the_profile(github: GitHub, service: GitHubNotifications):
    release = threading.Event()

    def slow(_token: str) -> dict[str, Any]:
        release.wait(5)
        return PROFILE

    github.fetch_profile = slow
    service.setProperty("showProfile", True)
    until(lambda: github.profile_tokens and settled(service)())
    assert service.property("notifications") and service.property("profile") == {}
    release.set()
    until(lambda: service.property("profile") == PROFILE)


def test_a_failed_profile_keeps_the_last_one(github: GitHub, service: GitHubNotifications):
    service.setProperty("showProfile", True)
    until(lambda: service.property("profile") == PROFILE)

    def offline(_token: str) -> dict[str, Any]:
        raise urllib.error.URLError("offline")

    github.fetch_profile = offline
    service.refresh()
    until(lambda: len(github.profile_tokens) == 2)
    wait(50)
    assert service.property("profile") == PROFILE and service.property("error") == ""


def test_a_rejected_token_clears_the_profile(github: GitHub, service: GitHubNotifications):
    service.setProperty("showProfile", True)
    until(lambda: service.property("profile") == PROFILE)
    github.fetch = rejected
    service.refresh()
    until(settled(service))
    assert service.property("profile") == {}


class Compressed(io.BytesIO):
    def getheader(self, _name: str) -> str:
        return "gzip"


def test_the_profile_is_one_request_to_github(monkeypatch: pytest.MonkeyPatch):
    days = [("2026-10-28", 0, "NONE"), ("2026-10-29", 5, "SECOND_QUARTILE")]
    viewer = {
        "login": "octocat",
        "name": None,
        "bio": None,
        "avatarUrl": PROFILE["avatarUrl"],
        "url": PROFILE["url"],
        "followers": {"totalCount": 12},
        "repositories": {"totalCount": 1149},
        "contributionsCollection": {
            "totalPullRequestContributions": 2,
            "contributionCalendar": {
                "totalContributions": 5,
                "weeks": [
                    {"contributionDays": [{"date": date, "contributionCount": count, "contributionLevel": level}]}
                    for date, count, level in days
                ],
            },
        },
    }
    answer = Compressed(gzip.compress(json.dumps({"data": {"viewer": viewer}}).encode()))

    def send(_request: urllib.request.Request, timeout: float) -> Compressed:
        return answer

    monkeypatch.setattr(urllib.request, "urlopen", send)
    assert GitHubDataManager._get_profile(TOKEN) == {**PROFILE, "name": "octocat", "bio": "", "repositories": 1149}


def test_a_saved_token_is_encrypted(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    file = tmp_path / "token"
    monkeypatch.setattr(auth, "_TOKEN_FILE", file)
    auth.save_token("gho_secret")
    assert b"gho_secret" not in file.read_bytes()
    assert auth.get_saved_token() == "gho_secret"


def device_code() -> dict[str, Any]:
    return {"device_code": "device", "user_code": "TEST-CODE", "verification_uri": "https://github.com/login/device"}


def test_a_cancelled_sign_in_cannot_save_a_late_token(
    github: GitHub, service: GitHubNotifications, monkeypatch: pytest.MonkeyPatch
):
    started, release = threading.Event(), threading.Event()
    saved: list[str] = []

    def poll(*args: Any, **_kwargs: Any) -> None:
        started.set()
        release.wait(2)
        args[2]("late-token")

    monkeypatch.setattr(auth, "request_device_code", device_code)
    monkeypatch.setattr(auth, "poll_for_token", poll)
    monkeypatch.setattr(auth, "save_token", saved.append)
    service.signIn()
    until(lambda: service.property("authCode") == "TEST-CODE")
    service.cancelSignIn()
    release.set()
    wait(50)
    assert saved == [] and not service.property("authBusy")


def test_a_sign_in_saves_the_token_on_the_gui_thread_and_fetches(
    github: GitHub, monkeypatch: pytest.MonkeyPatch, qapp: QGuiApplication
):
    saved: list[tuple[str, QThread | None]] = []
    monkeypatch.setattr(auth, "request_device_code", device_code)

    def poll(*args: Any, **_kwargs: Any) -> None:
        args[2]("new-token")

    def save(token: str) -> None:
        saved.append((token, QThread.currentThread()))

    monkeypatch.setattr(auth, "poll_for_token", poll)
    monkeypatch.setattr(auth, "save_token", save)
    service = GitHubNotifications()
    until(applied(service))
    monkeypatch.setattr(auth, "get_saved_token", lambda: saved[-1][0] if saved else "")
    service.signIn()
    until(lambda: github.tokens == ["new-token"] and settled(service)())
    assert saved == [("new-token", qapp.thread())]
    assert not service.property("authBusy") and not service.property("needsSignIn")
    service.deleteLater()


def test_qml_widget_shows_every_state_without_warnings(github: GitHub, monkeypatch: pytest.MonkeyPatch):
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []

    def collect_warnings(errors: list[QQmlError]) -> None:
        warnings.extend(error.toString() for error in errors)

    engine.warnings.connect(collect_warnings)
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Github" / "Github.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    settings = widget.property("settings")
    QQmlProperty.write(settings, "token", TOKEN)
    host = QQuickWindow()
    try:
        widget.setParentItem(host.contentItem())
        host.show()
        service = widget.findChild(GitHubNotifications)
        assert service is not None
        until(settled(service))
        label = find_item(widget, "label")
        assert label is not None and label.property("text") == ""
        settings.setProperty("label", "{count} unread {x}")
        assert label.property("text") == "2 unread {x}"
        QMetaObject.invokeMethod(widget, "togglePopup")
        wait(50)
        github.fetch = empty
        service.refresh()
        until(settled(service))
        assert label.property("text") == "0 unread {x}"
        github.fetch = rejected
        service.refresh()
        until(settled(service))
        # Without the token the popup's sign-in is used, of which there is none
        QQmlProperty.write(settings, "token", "")
        service.refresh()
        wait(50)
        assert service.property("needsSignIn")
        assert not warnings
    finally:
        widget.setParentItem(None)
        widget.deleteLater()
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)
        host.close()
        engine.deleteLater()
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete.value)
