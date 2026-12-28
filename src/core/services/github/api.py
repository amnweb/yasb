import gzip
import json
import logging
import threading
import urllib.error
import urllib.request
from collections.abc import Callable
from datetime import UTC
from typing import Any

from PyQt6.QtCore import QTimer

type NotificationsCallback = Callable[[list[dict[str, Any]]], None]


PROFILE_QUERY = """
{
  viewer {
    login
    name
    bio
    avatarUrl
    url
    followers { totalCount }
    repositories(ownerAffiliations: OWNER, privacy: PUBLIC) { totalCount }
    contributionsCollection {
      totalPullRequestContributions
      contributionCalendar {
        totalContributions
        weeks { contributionDays { date contributionCount contributionLevel } }
      }
    }
  }
}
"""
CONTRIBUTION_LEVELS = ("NONE", "FIRST_QUARTILE", "SECOND_QUARTILE", "THIRD_QUARTILE", "FOURTH_QUARTILE")


class GitHubDataManager:
    """
    Centralized manager for GitHub API data.
    """

    REQUEST_TIMEOUT = 15

    _shared_data: list[dict[str, Any]] = []
    _callbacks: list[NotificationsCallback] = []
    _lock = threading.Lock()
    _timer: QTimer | None = None
    _timer_interval: int = 300000  # Default 5 minutes
    _token: str | None = None
    _only_unread: bool = True
    _max_notification: int = 50
    _reason_filters: list[str] | None = None
    _show_comment_count: bool = False
    _profile: dict[str, Any] = {}
    _profile_request: int = 0
    _fetch_running: bool = False
    _request: int = 0
    _error: str = ""
    _rejected: bool = False

    @classmethod
    def initialize(
        cls,
        token: str,
        only_unread: bool = True,
        max_notification: int = 50,
        update_interval: int = 300,
        reason_filters: list[str] | None = None,
        show_comment_count: bool = False,
    ) -> bool:
        """
        Apply the settings and start the timer. Fetches at once when the timer wasn't running or a setting changes
        what GitHub returns, and returns whether it did.
        """
        filters = [reason.lower() for reason in reason_filters if reason] if reason_filters else None
        fetch_settings = (only_unread, max_notification, filters, show_comment_count)
        unchanged = token == cls._token and fetch_settings == (
            cls._only_unread,
            cls._max_notification,
            cls._reason_filters,
            cls._show_comment_count,
        )
        cls._timer_interval = update_interval * 1000
        if cls._timer is not None and unchanged:
            if cls._timer.interval() != cls._timer_interval:
                cls._timer.setInterval(cls._timer_interval)
            return False

        if token != cls._token:
            with cls._lock:
                cls._token = token
                cls._shared_data = []
                cls._profile = {}
                cls._error, cls._rejected, cls._fetch_running = "", False, False
                cls._request += 1
        cls._only_unread, cls._max_notification, cls._reason_filters, cls._show_comment_count = fetch_settings
        if cls._timer is None:
            cls._timer = QTimer()
            cls._timer.timeout.connect(cls._on_timer)
        cls._timer.setInterval(cls._timer_interval)
        cls._timer.start()

        cls._on_timer()
        return bool(token)

    @classmethod
    def stop(cls) -> None:
        """Stop the manager's timer."""
        if cls._timer is not None:
            cls._timer.stop()
            cls._timer = None

    @classmethod
    def _on_timer(cls) -> None:
        """Called by QTimer - triggers data fetch."""
        if cls._token:
            cls.fetch_notifications(
                cls._token,
                cls._only_unread,
                cls._max_notification,
                cls._reason_filters,
                cls._show_comment_count,
            )

    @classmethod
    def refresh(cls) -> None:
        """Trigger an immediate data refresh (same as a timer tick)."""
        cls._on_timer()

    @classmethod
    def get_token(cls) -> str | None:
        return cls._token

    @classmethod
    def set_token(cls, token: str) -> None:
        """Update the token after OAuth and trigger an immediate fetch."""
        cls._token = token
        cls._on_timer()

    @classmethod
    def register_callback(cls, callback: NotificationsCallback) -> None:
        """Register a callback to be called when data is updated."""
        with cls._lock:
            if callback not in cls._callbacks:
                cls._callbacks.append(callback)

    @classmethod
    def unregister_callback(cls, callback: NotificationsCallback) -> None:
        """Unregister a callback. The timer stops with the last one, until the next initialize."""
        with cls._lock:
            if callback in cls._callbacks:
                cls._callbacks.remove(callback)
            last = not cls._callbacks
        if last:
            cls.stop()

    @classmethod
    def get_data(cls) -> list[dict[str, Any]]:
        """Get the current shared notification data."""
        with cls._lock:
            return cls._shared_data.copy()

    @classmethod
    def get_profile(cls) -> dict[str, Any]:
        with cls._lock:
            return cls._profile

    @classmethod
    def get_state(cls) -> tuple[bool, str, bool]:
        """Whether a fetch is running, the error of the last one, and whether GitHub rejected the token."""
        with cls._lock:
            return cls._fetch_running, cls._error, cls._rejected

    @classmethod
    def _notify(cls) -> None:
        """Call every callback with the current data, on the thread that changed it."""
        with cls._lock:
            data = cls._shared_data.copy()
            callbacks = cls._callbacks.copy()
        for callback in callbacks:
            try:
                callback(data)
            except Exception as e:
                logging.error("GitHubDataManager error calling callback: %s", e)

    @classmethod
    def fetch_notifications(
        cls,
        token: str,
        only_unread: bool = True,
        max_notification: int = 50,
        reason_filters: list[str] | None = None,
        show_comment_count: bool = False,
    ) -> None:
        """
        Fetch notifications from GitHub API in a background thread.
        Calls all registered callbacks when it starts, and when it ends with the new data. A failed fetch keeps the
        data and sets the error; the answer to a fetch that a newer one replaced is dropped.
        """

        with cls._lock:
            cls._request += 1
            request = cls._request
            cls._fetch_running = True
        cls._notify()

        def _fetch():
            data: list[dict[str, Any]] | None = None
            error, rejected = "", False
            try:
                data = cls._get_all_notifications(
                    token,
                    only_unread,
                    max_notification,
                    reason_filters,
                    show_comment_count,
                )
            except urllib.error.HTTPError as e:
                error, rejected = f"GitHub returned HTTP {e.code}.", e.code == 401
            except TimeoutError:
                error = "GitHub took too long to respond."
            except OSError:
                # URLError, connection resets and SSL errors
                error = "Could not connect to GitHub."
            except Exception:
                error = "Could not fetch GitHub notifications."
                logging.exception(error)
            with cls._lock:
                if request != cls._request:
                    return
                if data is not None or rejected:
                    cls._shared_data = data or []
                if rejected:
                    cls._profile = {}
                cls._error, cls._rejected, cls._fetch_running = error, rejected, False
            cls._notify()

        threading.Thread(target=_fetch, daemon=True).start()

    @classmethod
    def fetch_profile(cls) -> None:
        with cls._lock:
            token = cls._token
            if not token or cls._profile_request == cls._request:
                return
            cls._profile_request = cls._request
        threading.Thread(target=cls._fetch_profile, args=(token,), daemon=True).start()

    @classmethod
    def _fetch_profile(cls, token: str) -> None:
        try:
            profile = cls._get_profile(token)
        except Exception as e:
            logging.error("GitHubDataManager error fetching the profile: %s", e)
            return
        with cls._lock:
            if token != cls._token:
                return
            cls._profile = profile
        cls._notify()

    @classmethod
    def mark_as_read(cls, notification_id: str, token: str | None = None) -> None:
        """
        Mark a single notification as read.
        - Always syncs to GitHub API in a background thread.
        - Updates local shared data and notifies bar widget callbacks only
          when the given token matches the bar widget's token.
        """
        effective_token = token or cls._token

        # Update local data only if same account as bar widget
        if effective_token and effective_token == cls._token:
            with cls._lock:
                for notification in cls._shared_data:
                    if notification["id"] == notification_id:
                        notification["unread"] = False
                        break
                data_copy = cls._shared_data.copy()
                callbacks = cls._callbacks.copy()

            for callback in callbacks:
                try:
                    callback(data_copy)
                except Exception as e:
                    logging.error("GitHubDataManager error calling callback: %s", e)

        # Sync to GitHub API in background
        if effective_token:
            threading.Thread(
                target=lambda: cls._sync_notification_read(notification_id, effective_token), daemon=True
            ).start()

    @classmethod
    def _sync_notification_read(cls, notification_id: str, token: str) -> None:
        """Sync single notification as read with GitHub API."""
        headers = {"Authorization": f"token {token}", "Accept": "application/vnd.github.v3+json"}
        url = f"https://api.github.com/notifications/threads/{notification_id}"
        req = urllib.request.Request(url, headers=headers, method="PATCH")
        try:
            with urllib.request.urlopen(req, timeout=cls.REQUEST_TIMEOUT):
                pass
        except urllib.error.HTTPError as e:
            logging.error("GitHubDataManager HTTP error marking notification as read: %s - %s", e.code, e.reason)
        except OSError as e:
            logging.error("GitHubDataManager network error marking notification as read: %s", e)
        except Exception as e:
            logging.error("GitHubDataManager error marking notification as read: %s", e)

    @classmethod
    def mark_all_as_read(cls, token: str) -> None:
        """
        Mark all notifications as read.
        - Always syncs to GitHub API in a background thread.
        - Updates local shared data and notifies bar widget callbacks only
          when the given token matches the bar widget's token.
        """
        # Update local data only if same account as bar widget
        if token and token == cls._token:
            with cls._lock:
                for notification in cls._shared_data:
                    notification["unread"] = False
                data_copy = cls._shared_data.copy()
                callbacks = cls._callbacks.copy()

            for callback in callbacks:
                try:
                    callback(data_copy)
                except Exception as e:
                    logging.error("GitHubDataManager error calling callback: %s", e)

        # Sync to GitHub API in background
        def _sync():
            try:
                from datetime import datetime

                headers = {
                    "Authorization": f"token {token}",
                    "Accept": "application/vnd.github.v3+json",
                    "Content-Type": "application/json",
                }
                last_read_at = datetime.now(UTC).strftime("%Y-%m-%dT%H:%M:%SZ")
                data = json.dumps({"last_read_at": last_read_at}).encode("utf-8")
                url = "https://api.github.com/notifications"
                req = urllib.request.Request(url, headers=headers, data=data, method="PUT")
                with urllib.request.urlopen(req, timeout=cls.REQUEST_TIMEOUT):
                    logging.info("GitHubDataManager marked all notifications as read on GitHub")
            except urllib.error.HTTPError as e:
                logging.error("GitHubDataManager HTTP error marking all as read: %s - %s", e.code, e.reason)
            except OSError as e:
                logging.error("GitHubDataManager network error marking all as read: %s", e)
            except Exception as e:
                logging.error("GitHubDataManager error marking all as read: %s", e)

        threading.Thread(target=_sync, daemon=True).start()

    @classmethod
    def fetch_all_notifications(
        cls, token: str, max_notification: int = 100, show_comment_count: bool = False
    ) -> list[dict[str, Any]]:
        """Fetch all notifications (read + unread) for a given token.

        This is the public entry point for on-demand fetching by the quick launch
        provider and any other consumer. It lets exceptions propagate so callers can
        show proper error messages.
        """
        return cls._get_all_notifications(
            token, only_unread=False, max_notification=max_notification, show_comment_count=show_comment_count
        )

    @staticmethod
    def _parse_link_header(header: str) -> dict[str, str]:
        """Parse the GitHub ``Link`` header into a dict of rel -> URL."""
        links: dict[str, str] = {}
        for part in header.split(","):
            section = part.split(";")
            if len(section) < 2:
                continue
            url = section[0].strip().strip("<>")
            for param in section[1:]:
                param = param.strip()
                if param.startswith('rel="') and param.endswith('"'):
                    rel = param[5:-1]
                    links[rel] = url
        return links

    @classmethod
    def _get_all_notifications(
        cls,
        token: str,
        only_unread: bool,
        max_notification: int,
        reason_filters: list[str] | None = None,
        show_comment_count: bool = False,
    ) -> list[dict[str, Any]]:
        """Core fetch + GraphQL enrichment logic. Raises on network/API errors."""
        headers = {"Authorization": f"token {token}", "Accept": "application/vnd.github.v3+json"}
        per_page = min(max_notification, 50)  # GitHub API caps per_page at 50
        params = {
            "all": "false" if only_unread else "true",
            "participating": "false",
            "per_page": per_page,
        }

        url = "https://api.github.com/notifications"
        query_string = "&".join(f"{k}={v}" for k, v in params.items())
        next_url: str | None = f"{url}?{query_string}"

        all_notifications: list[dict[str, Any]] = []
        while next_url and len(all_notifications) < max_notification:
            req = urllib.request.Request(next_url, headers=headers)
            with urllib.request.urlopen(req, timeout=cls.REQUEST_TIMEOUT) as response:
                page = json.loads(response.read().decode())
                all_notifications.extend(page)

                # Check for next page via Link header
                link_header = response.getheader("Link")
                if link_header:
                    links = cls._parse_link_header(link_header)
                    next_url = links.get("next")
                else:
                    next_url = None

        # Trim to requested maximum
        all_notifications = all_notifications[:max_notification]

        result: list[dict[str, Any]] = []
        if all_notifications:
            for notification in all_notifications:
                # Extract nested values once
                repository = notification["repository"]
                subject = notification["subject"]
                repo_full_name = repository["full_name"]
                subject_type = subject["type"]
                subject_url = subject["url"]
                if subject_type == "PullRequest":
                    github_url = subject_url.replace("api.github.com/repos", "github.com").replace("/pulls/", "/pull/")
                elif subject_type == "Release":
                    github_url = f"https://github.com/{repo_full_name}/releases"
                elif subject_type in ("Issue", "Discussion"):
                    github_url = subject_url.replace("api.github.com/repos", "github.com")
                elif subject_type == "CheckSuite":
                    # CheckSuite notifications don't provide a direct URL in the API
                    github_url = f"https://github.com/{repo_full_name}/actions"
                else:
                    github_url = repository["html_url"]

                result.append(
                    {
                        "id": notification["id"],
                        "repository": repo_full_name,
                        "title": subject["title"],
                        "type": subject_type,
                        "url": github_url,
                        "unread": notification["unread"],
                        "reason": notification.get("reason", ""),
                        "comment_count": None,
                        "updated_at": notification.get("updated_at", ""),
                        "__subject_api_url": subject_url,
                    }
                )

        # Filter by reason (set lookup is O(1) vs list lookup O(n))
        if reason_filters:
            normalized_filters = {reason.lower() for reason in reason_filters if reason}
            if normalized_filters:
                result = [item for item in result if item.get("reason", "").lower() in normalized_filters]

        if token:
            cls._enrich_notifications(
                token,
                result,
                include_comment_count=show_comment_count,
            )

        for item in result:
            item.pop("__subject_api_url", None)

        return result

    @classmethod
    def _get_profile(cls, token: str) -> dict[str, Any]:
        request = urllib.request.Request(
            "https://api.github.com/graphql",
            data=json.dumps({"query": PROFILE_QUERY}).encode("utf-8"),
            headers={
                "Authorization": f"Bearer {token}",
                "Content-Type": "application/json",
                "Accept-Encoding": "gzip",
            },
            method="POST",
        )
        with urllib.request.urlopen(request, timeout=cls.REQUEST_TIMEOUT) as response:
            body = response.read()
            if response.getheader("Content-Encoding") == "gzip":
                body = gzip.decompress(body)
        answer = json.loads(body)
        if errors := answer.get("errors"):
            raise RuntimeError(f"GitHub answered with errors: {errors}")

        viewer = answer["data"]["viewer"]
        year = viewer["contributionsCollection"]
        calendar = year["contributionCalendar"]
        return {
            "login": viewer["login"],
            "name": viewer["name"] or viewer["login"],
            "bio": viewer["bio"] or "",
            "avatarUrl": viewer["avatarUrl"],
            "url": viewer["url"],
            "followers": viewer["followers"]["totalCount"],
            "repositories": viewer["repositories"]["totalCount"],
            "contributions": calendar["totalContributions"],
            "pullRequests": year["totalPullRequestContributions"],
            "days": [
                {
                    "date": day["date"],
                    "count": day["contributionCount"],
                    "level": CONTRIBUTION_LEVELS.index(day["contributionLevel"]),
                }
                for week in calendar["weeks"]
                for day in week["contributionDays"]
            ],
        }

    @classmethod
    def _enrich_notifications(
        cls,
        token: str,
        notifications: list[dict[str, Any]],
        *,
        include_comment_count: bool,
    ) -> None:
        query_parts: list[str] = []
        alias_map: dict[str, tuple[dict[str, Any], str]] = {}

        for index, notification in enumerate(notifications):
            subject_type = notification.get("type")
            subject_url = notification.get("__subject_api_url")
            if subject_type not in {"Issue", "PullRequest", "Discussion"} or not subject_url:
                continue

            parsed = cls._parse_subject_metadata(subject_url)
            if not parsed:
                continue

            owner, repo, number = parsed
            alias = f"n{index}"

            # Build GraphQL fragment based on type
            if subject_type == "Issue":
                fields = "state comments { totalCount }" if include_comment_count else "state"
                fragment = f'{alias}: repository(owner: "{owner}", name: "{repo}") {{ issue(number: {number}) {{ {fields} }} }}'
            elif subject_type == "PullRequest":
                if include_comment_count:
                    fields = "state mergedAt isDraft comments { totalCount } reviewThreads { totalCount }"
                else:
                    fields = "state mergedAt isDraft"
                fragment = f'{alias}: repository(owner: "{owner}", name: "{repo}") {{ pullRequest(number: {number}) {{ {fields} }} }}'
            elif subject_type == "Discussion":
                fields = "isAnswered comments { totalCount }" if include_comment_count else "isAnswered"
                fragment = f'{alias}: repository(owner: "{owner}", name: "{repo}") {{ discussion(number: {number}) {{ {fields} }} }}'
            else:
                continue

            query_parts.append(fragment)
            alias_map[alias] = (notification, subject_type)

        if not query_parts:
            return

        selection = "\n".join(query_parts)
        graphql_query = f"query {{\n{selection}}}"
        payload = json.dumps({"query": graphql_query}).encode("utf-8")

        headers = {
            "Authorization": f"Bearer {token}",
            "Content-Type": "application/json",
        }

        request = urllib.request.Request("https://api.github.com/graphql", data=payload, headers=headers, method="POST")

        try:
            with urllib.request.urlopen(request, timeout=cls.REQUEST_TIMEOUT) as response:
                data = json.loads(response.read().decode())

            if data.get("errors"):
                logging.warning("GitHubDataManager GraphQL errors: %s", data["errors"])
                return

            result_data = data.get("data", {})
            for alias, (notification, subject_type) in alias_map.items():
                repo_data = result_data.get(alias)
                if not repo_data:
                    continue

                if subject_type == "Issue":
                    issue_data = repo_data.get("issue")
                    if not issue_data:
                        continue

                    state_value = issue_data.get("state")
                    if isinstance(state_value, str):
                        notification["issue_state"] = state_value.lower()
                    else:
                        notification.pop("issue_state", None)

                    if include_comment_count and issue_data.get("comments") is not None:
                        total_count = issue_data["comments"].get("totalCount")
                        if isinstance(total_count, int):
                            notification["comment_count"] = total_count
                elif subject_type == "PullRequest":
                    pr_data = repo_data.get("pullRequest")
                    if not pr_data:
                        continue

                    state_value = pr_data.get("state")
                    if isinstance(state_value, str):
                        notification["pull_request_state"] = state_value.lower()
                    else:
                        notification.pop("pull_request_state", None)

                    notification["pull_request_is_merged"] = bool(pr_data.get("mergedAt"))

                    is_draft_value = pr_data.get("isDraft")
                    if isinstance(is_draft_value, bool):
                        notification["pull_request_is_draft"] = is_draft_value
                    else:
                        notification.pop("pull_request_is_draft", None)

                    if include_comment_count:
                        base_comments = pr_data.get("comments", {}).get("totalCount")
                        review_threads = pr_data.get("reviewThreads", {}).get("totalCount")
                        total_comments = 0
                        if isinstance(base_comments, int):
                            total_comments += base_comments
                        if isinstance(review_threads, int):
                            total_comments += review_threads
                        notification["comment_count"] = total_comments
                elif subject_type == "Discussion":
                    discussion_data = repo_data.get("discussion")
                    if not discussion_data:
                        continue

                    is_answered_value = discussion_data.get("isAnswered")
                    if isinstance(is_answered_value, bool):
                        notification["discussion_is_answered"] = is_answered_value
                    else:
                        notification.pop("discussion_is_answered", None)

                    if include_comment_count and discussion_data.get("comments") is not None:
                        total_count = discussion_data["comments"].get("totalCount")
                        if isinstance(total_count, int):
                            notification["comment_count"] = total_count
        except urllib.error.HTTPError as exc:
            logging.error(
                "GitHubDataManager GraphQL HTTP error: %s - %s", getattr(exc, "code", "?"), getattr(exc, "reason", "")
            )
        except OSError as exc:
            logging.error("GitHubDataManager network error enriching notifications via GraphQL: %s", exc)
        except Exception as exc:
            logging.error("GitHubDataManager unexpected error enriching notifications: %s", exc)

    @staticmethod
    def _parse_subject_metadata(subject_url: str) -> tuple[str, str, int] | None:
        try:
            cleaned_url = subject_url.rstrip("/")
            parts = cleaned_url.split("/")
            if len(parts) < 8:
                return None
            owner = parts[4]
            repo = parts[5]
            identifier = parts[-1]
            number = int(identifier.split("?")[0])
            return owner, repo, number
        except IndexError, ValueError:
            return None
