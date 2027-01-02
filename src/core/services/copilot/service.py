"""GitHub Copilot AI credits usage service."""

import calendar
import http.client
import json
import logging
import os
import urllib.error
import urllib.parse
import urllib.request
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import UTC, datetime
from typing import Any, cast

from PyQt6 import sip
from PyQt6.QtCore import QDateTime, QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.http_utils import ResponseTooLargeError, is_valid_http_url, read_bounded_json
from core.utils.http_utils import ssl_context as _ssl_context
from core.utils.qml import qml_property
from core.utils.worker import run_in_worker

logger = logging.getLogger("copilot")

DEFAULT_API_BASE = "https://api.github.com"
API_VERSION = "2026-03-10"
PLAN_ALLOWANCES: dict[str, int] = {
    "pro": 1500,
    "pro_plus": 7000,
    "max": 20000,
}

type CopilotFetcher = Callable[[str, str, int], tuple[dict[str, Any] | None, int, str | None]]

_MAX_RESPONSE_BYTES = 4 * 1024 * 1024


def _default_fetcher(url: str, token: str, timeout: int) -> tuple[dict[str, Any] | None, int, str | None]:
    if not is_valid_http_url(url, allow_http_remote=False):
        return None, 0, "Invalid API URL"
    headers = {
        "Accept": "application/vnd.github+json",
        "Authorization": f"Bearer {token}",
        "X-GitHub-Api-Version": API_VERSION,
        "User-Agent": "YASB-Copilot-Widget",
    }
    request = urllib.request.Request(url, headers=headers, method="GET")
    try:
        with urllib.request.urlopen(request, timeout=timeout, context=_ssl_context()) as response:
            payload = read_bounded_json(response, _MAX_RESPONSE_BYTES)
            return (cast(dict[str, Any], payload) if isinstance(payload, dict) else None), response.status, None
    except ResponseTooLargeError:
        return None, 0, "Response too large"
    except urllib.error.HTTPError as err:
        return None, err.code, None
    except urllib.error.URLError as err:
        reason = str(err.reason).lower()
        if "timed out" in reason:
            return None, 0, "Request timed out"
        if "getaddrinfo" in reason or "name or service not known" in reason or "no such host" in reason:
            return None, 0, "No internet connection"
        return None, 0, "Connection failed"
    except http.client.HTTPException, OSError:
        return None, 0, "Connection failed"
    except UnicodeDecodeError, json.JSONDecodeError:
        return None, 0, "Invalid JSON response"


def _parse_monthly_usage(data: dict[str, Any]) -> tuple[float, float, list[dict[str, Any]]]:
    total_credits = 0.0
    total_cost = 0.0
    by_model: dict[str, float] = {}
    for raw_item in data.get("usageItems", []):
        if not isinstance(raw_item, dict):
            continue
        item = cast(dict[str, Any], raw_item)
        if "copilot" not in str(item.get("product", "")).lower():
            continue
        model = str(item.get("model") or "Unknown")
        quantity = float(item.get("grossQuantity") or item.get("netQuantity") or 0.0)
        amount = float(item.get("grossAmount", 0.0) or 0.0)
        total_credits += quantity
        total_cost += amount
        by_model[model] = by_model.get(model, 0.0) + quantity
    sorted_models = [
        {"model": m, "credits": c} for m, c in sorted(by_model.items(), key=lambda pair: pair[1], reverse=True)
    ]
    return total_credits, total_cost, sorted_models


class CopilotUsageMonitor(QObject):
    """Fetches GitHub Copilot AI credit usage off the GUI thread with a mockable fetcher."""

    dataChanged = pyqtSignal()
    settingsChanged = pyqtSignal()
    stateChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None, *, fetcher: CopilotFetcher | None = None) -> None:
        super().__init__(parent)
        self._fetcher = fetcher or _default_fetcher
        self._token = ""
        self._plan = "pro"
        self._update_interval = 3600000
        self._include_chart = True
        self._api_base_url = DEFAULT_API_BASE
        self._timeout = 30
        self._active = True

        self._loading = False
        self._error = ""
        self._generation = 0
        self._username = ""
        self._total_credits = 0.0
        self._total_cost = 0.0
        self._credits_by_model: list[dict[str, Any]] = []
        self._daily_usage: list[dict[str, Any]] = []
        self._daily_cache: dict[str, float] = {}
        self._last_updated = QDateTime()

        self._timer = QTimer(self)
        self._timer.timeout.connect(self.refresh)
        self._debounce = QTimer(self)
        self._debounce.setSingleShot(True)
        self._debounce.setInterval(0)
        self._debounce.timeout.connect(self._apply_active)

        self._debounce.start()

    def _effective_token(self) -> str:
        if self._token == "env":
            return os.getenv("YASB_COPILOT_TOKEN", "").strip()
        return self._token.strip()

    def _apply_active(self) -> None:
        if sip.isdeleted(self):
            return
        if not self._active:
            self._timer.stop()
            return
        if not self._effective_token():
            self._timer.stop()
            if self._error != "Token not configured":
                self._error = "Token not configured"
                self._loading = False
                self.stateChanged.emit()
            return
        self._timer.start(max(60000, self._update_interval))
        self.refresh()

    def _schedule_apply(self) -> None:
        if self._active:
            self._debounce.start()

    @pyqtProperty(str, notify=settingsChanged)
    def token(self) -> str:
        return self._token

    @token.setter
    def token(self, value: str) -> None:
        if value != self._token:
            self._token = value
            self._username = ""
            self._daily_cache.clear()
            self._generation += 1
            self._loading = False
            self.settingsChanged.emit()
            self._schedule_apply()

    @pyqtProperty(str, notify=settingsChanged)
    def plan(self) -> str:
        return self._plan

    @plan.setter
    def plan(self, value: str) -> None:
        normalized = value if value in PLAN_ALLOWANCES else "pro"
        if normalized != self._plan:
            self._plan = normalized
            self.settingsChanged.emit()
            self.dataChanged.emit()

    @pyqtProperty(int, notify=settingsChanged)
    def updateInterval(self) -> int:
        return self._update_interval

    @updateInterval.setter
    def updateInterval(self, value: int) -> None:
        clamped = max(60000, int(value))
        if clamped != self._update_interval:
            self._update_interval = clamped
            self.settingsChanged.emit()
            if self._active:
                self._timer.start(self._update_interval)

    @pyqtProperty(bool, notify=settingsChanged)
    def includeChart(self) -> bool:
        return self._include_chart

    @includeChart.setter
    def includeChart(self, value: bool) -> None:
        flag = bool(value)
        if flag != self._include_chart:
            self._include_chart = flag
            self.settingsChanged.emit()
            if not flag:
                if self._daily_usage:
                    self._daily_usage = []
                    self.dataChanged.emit()
            elif not self._daily_usage and self._effective_token():
                self._schedule_apply()

    @pyqtProperty(str, notify=settingsChanged)
    def apiBaseUrl(self) -> str:
        return self._api_base_url

    @apiBaseUrl.setter
    def apiBaseUrl(self, value: str) -> None:
        cleaned = (value or DEFAULT_API_BASE).strip().rstrip("/")
        if cleaned != self._api_base_url:
            self._api_base_url = cleaned
            self._username = ""
            self._daily_cache.clear()
            self._generation += 1
            self._loading = False
            self.settingsChanged.emit()
            self._schedule_apply()

    @pyqtProperty(int, notify=settingsChanged)
    def timeout(self) -> int:
        return self._timeout

    @timeout.setter
    def timeout(self, value: int) -> None:
        clamped = max(1, int(value))
        if clamped != self._timeout:
            self._timeout = clamped
            self.settingsChanged.emit()

    @pyqtProperty(bool, notify=settingsChanged)
    def active(self) -> bool:
        return self._active

    @active.setter
    def active(self, value: bool) -> None:
        if bool(value) != self._active:
            self._active = bool(value)
            self.settingsChanged.emit()
            if not self._active:
                self._debounce.stop()
                self._timer.stop()
            else:
                self._schedule_apply()

    @qml_property(bool, notify=settingsChanged)
    def hasToken(self) -> bool:
        return bool(self._effective_token())

    @qml_property(bool, notify=stateChanged)
    def loading(self) -> bool:
        return self._loading

    @qml_property(str, notify=stateChanged)
    def error(self) -> str:
        return self._error

    @qml_property(str, notify=dataChanged)
    def username(self) -> str:
        return self._username

    @qml_property(int, notify=dataChanged)
    def allowance(self) -> int:
        return PLAN_ALLOWANCES[self._plan]

    @qml_property(float, notify=dataChanged)
    def totalCredits(self) -> float:
        return self._total_credits

    @qml_property(float, notify=dataChanged)
    def totalCost(self) -> float:
        return self._total_cost

    @qml_property(float, notify=dataChanged)
    def percentUsed(self) -> float:
        limit = self.allowance
        return (self._total_credits / limit * 100.0) if limit > 0 else 0.0

    @qml_property("QVariant", notify=dataChanged)
    def creditsByModel(self) -> list[dict[str, Any]]:
        return self._credits_by_model

    @qml_property("QVariant", notify=dataChanged)
    def dailyUsage(self) -> list[dict[str, Any]]:
        return self._daily_usage

    @qml_property(QDateTime, notify=dataChanged)
    def lastUpdated(self) -> QDateTime:
        return self._last_updated

    def _fetch_work(
        self,
        token: str,
        base_url: str,
        username: str,
        timeout: int,
        include_chart: bool,
        daily_cache: dict[str, float],
    ) -> dict[str, Any]:
        if not username:
            user_data, status_code, error = self._fetcher(f"{base_url}/user", token, timeout)
            if error:
                return {"error": error}
            if status_code == 401:
                return {"error": "Invalid token"}
            if status_code != 200 or not user_data or not user_data.get("login"):
                return {"error": f"Failed to get user: {status_code}"}
            username = str(user_data["login"])

        now = datetime.now(UTC)
        safe_user = urllib.parse.quote(username, safe="")
        usage_url = f"{base_url}/users/{safe_user}/settings/billing/ai_credit/usage?year={now.year}&month={now.month}"
        data, status_code, error = self._fetcher(usage_url, token, timeout)
        if error:
            return {"error": error}
        if status_code == 403:
            return {"error": "Access denied. Token needs Plan/Billing permission."}
        if status_code == 404:
            return {"error": "Requires Copilot Pro/Pro+/Max subscription."}
        if status_code != 200 or data is None:
            return {"error": f"API error: {status_code}"}

        total_credits, total_cost, by_model = _parse_monthly_usage(data)
        daily_usage: list[dict[str, Any]] = []
        updated_cache = dict(daily_cache)
        if include_chart:
            daily_usage = self._fetch_daily(
                now,
                data,
                token,
                base_url,
                safe_user,
                timeout,
                updated_cache,
                has_usage=total_credits > 0.0 or bool(by_model),
            )

        return {
            "error": "",
            "username": username,
            "total_credits": total_credits,
            "total_cost": total_cost,
            "credits_by_model": by_model,
            "daily_usage": daily_usage,
            "daily_cache": updated_cache,
        }

    def _fetch_daily(
        self,
        now: datetime,
        monthly_data: dict[str, Any],
        token: str,
        base_url: str,
        safe_user: str,
        timeout: int,
        daily_cache: dict[str, float],
        *,
        has_usage: bool = True,
    ) -> list[dict[str, Any]]:
        raw_tp = monthly_data.get("timePeriod")
        tp = cast(dict[str, Any], raw_tp) if isinstance(raw_tp, dict) else {}
        year = int(tp.get("year", now.year))
        month = int(tp.get("month", now.month))
        days_in_month = calendar.monthrange(year, month)[1]
        current_day = now.day if (year, month) == (now.year, now.month) else days_in_month

        month_prefix = f"{year}-{month:02d}"
        if daily_cache and not any(k.startswith(month_prefix) for k in daily_cache):
            daily_cache.clear()

        if not has_usage:
            return [{"date": f"{year}-{month:02d}-{day:02d}", "credits": 0.0} for day in range(1, days_in_month + 1)]

        to_fetch = [
            day
            for day in range(1, current_day + 1)
            if day == current_day or f"{year}-{month:02d}-{day:02d}" not in daily_cache
        ]

        def fetch_day(day: int) -> tuple[str, float, bool]:
            date_str = f"{year}-{month:02d}-{day:02d}"
            url = f"{base_url}/users/{safe_user}/settings/billing/ai_credit/usage?year={year}&month={month}&day={day}"
            payload, code, _ = self._fetcher(url, token, min(timeout, 10))
            if code == 200 and payload is not None:
                total = sum(
                    float(item.get("grossQuantity") or item.get("netQuantity") or 0.0)
                    for item in payload.get("usageItems", [])
                    if isinstance(item, dict) and "copilot" in str(item.get("product", "")).lower()
                )
                return date_str, total, True
            return date_str, 0.0, False

        if len(to_fetch) == 1:
            date_str, val, ok = fetch_day(to_fetch[0])
            if ok:
                daily_cache[date_str] = val
        elif to_fetch:
            with ThreadPoolExecutor(max_workers=min(3, len(to_fetch))) as executor:
                futures = [executor.submit(fetch_day, day) for day in to_fetch]
                for future in as_completed(futures):
                    date_str, val, ok = future.result()
                    if ok:
                        daily_cache[date_str] = val

        return [
            {
                "date": f"{year}-{month:02d}-{day:02d}",
                "credits": daily_cache.get(f"{year}-{month:02d}-{day:02d}", 0.0) if day <= current_day else 0.0,
            }
            for day in range(1, days_in_month + 1)
        ]

    @pyqtSlot()
    def refresh(self) -> None:
        token = self._effective_token()
        if not token:
            self._error = "Token not configured"
            self._loading = False
            self.stateChanged.emit()
            return
        if self._loading:
            return
        self._loading = True
        self._error = ""
        self._generation += 1
        generation = self._generation
        self.stateChanged.emit()

        base_url = self._api_base_url
        username = self._username
        timeout = self._timeout
        include_chart = self._include_chart
        daily_cache = dict(self._daily_cache)
        run_in_worker(
            lambda: self._fetch_work(token, base_url, username, timeout, include_chart, daily_cache),
            lambda result, error: self._on_done(generation, result, error),
            "Failed to fetch Copilot usage",
        )

    def _on_done(self, generation: int, result: object, error: str) -> None:
        if sip.isdeleted(self) or generation != self._generation:
            return
        self._loading = False
        if error:
            self._error = error
            self.stateChanged.emit()
            return
        if isinstance(result, dict):
            res = cast(dict[str, Any], result)
            err = str(res.get("error") or "")
            if err:
                self._error = err
                self.stateChanged.emit()
                return
            self._error = ""
            self._username = str(res["username"])
            self._total_credits = float(res["total_credits"])
            self._total_cost = float(res["total_cost"])
            self._credits_by_model = list(res["credits_by_model"])
            self._daily_usage = list(res["daily_usage"])
            self._daily_cache = dict(res["daily_cache"])
            self._last_updated = QDateTime.currentDateTime()
            self.stateChanged.emit()
            self.dataChanged.emit()
