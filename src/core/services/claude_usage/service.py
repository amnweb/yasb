"""Claude Code local token usage and optional status polling service."""

import http.client
import json
import logging
import os
import threading
import time
import urllib.error
import urllib.request
from datetime import datetime, timedelta
from pathlib import Path
from typing import Any, cast

from PyQt6 import sip
from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.http_utils import is_valid_http_url, read_bounded_json
from core.utils.http_utils import ssl_context as _ssl_context
from core.utils.qml import qml_property
from core.utils.worker import run_in_worker

logger = logging.getLogger("claude_usage")

DEFAULT_STATUS_URL = "https://status.claude.com/api/v2/status.json"
STATUS_LEVELS = ("critical", "major", "minor", "none", "unknown")
DAILY_RETENTION_DAYS = 400
HOURLY_RETENTION_DAYS = 15
_TOKEN_SLOTS = 4
_HEAD_CHECK_BYTES = 256
_MAX_STATUS_BYTES = 1024 * 1024


def format_token_count(value: int) -> str:
    if value < 1000:
        return str(max(0, value))
    if value < 1_000_000:
        return f"{value / 1000:.1f}K"
    if value < 1_000_000_000:
        return f"{value / 1_000_000:.1f}M"
    return f"{value / 1_000_000_000:.1f}B"


def _resolve_claude_dir(configured: str) -> Path:
    raw = configured.strip() or os.environ.get("CLAUDE_CONFIG_DIR", "").strip()
    if raw:
        return Path(os.path.expandvars(os.path.expanduser(raw)))
    return Path.home() / ".claude"


def _add4(dst: list[int], src: list[int]) -> None:
    for i in range(_TOKEN_SLOTS):
        dst[i] += src[i]


def _safe_int(value: Any) -> int:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        return 0
    try:
        return max(0, int(value))
    except ValueError, OverflowError:
        return 0


def _clone_agg(agg: dict[str, Any]) -> dict[str, Any]:
    return {
        "daily": {dk: {m: list(c) for m, c in models.items()} for dk, models in agg["daily"].items()},
        "hourly": {hk: list(c) for hk, c in agg["hourly"].items()},
        "sessions": {
            sid: {
                "t": list(info["t"]),
                "models": {m: list(c) for m, c in info["models"].items()},
                "first": info["first"],
                "last": info["last"],
            }
            for sid, info in agg["sessions"].items()
        },
    }


def _walk_jsonl(root: Path, cutoff_ns: int) -> list[tuple[str, int, int]]:
    if not root.is_dir():
        return []
    found: list[tuple[str, int, int]] = []
    stack = [str(root)]
    while stack:
        current = stack.pop()
        try:
            with os.scandir(current) as entries:
                for entry in entries:
                    try:
                        if entry.is_dir(follow_symlinks=False):
                            stack.append(entry.path)
                        elif entry.name.endswith(".jsonl") and entry.is_file(follow_symlinks=False):
                            st = entry.stat(follow_symlinks=False)
                            if st.st_mtime_ns >= cutoff_ns:
                                found.append((entry.path, st.st_mtime_ns, st.st_size))
                    except OSError:
                        continue
        except OSError:
            continue
    found.sort(key=lambda item: item[0])
    return found


def _parse_jsonl_file(path: str, cached: dict[str, Any] | None = None) -> dict[str, Any]:
    offset = 0
    head = b""
    agg: dict[str, Any] = {"daily": {}, "hourly": {}, "sessions": {}}

    local_tz = datetime.now().astimezone().tzinfo
    iso_cache: dict[str, tuple[str, str, float]] = {}

    try:
        with open(path, "rb") as handle:
            if cached is not None and cached["offset"] > 0:
                cached_offset = int(cached["offset"])
                cached_head = bytes(cached["head"])
                handle.seek(0, os.SEEK_END)
                file_size = handle.tell()
                if file_size >= cached_offset:
                    handle.seek(0)
                    if handle.read(len(cached_head)) == cached_head:
                        offset = cached_offset
                        head = cached_head
                        agg = _clone_agg(cached["agg"])

            daily: dict[str, dict[str, list[int]]] = agg["daily"]
            hourly: dict[str, list[int]] = agg["hourly"]
            sessions: dict[str, dict[str, Any]] = agg["sessions"]

            handle.seek(offset)
            new_offset = offset
            while raw_line := handle.readline():
                has_newline = raw_line.endswith(b"\n")
                if b"usage" not in raw_line:
                    if has_newline:
                        new_offset += len(raw_line)
                        continue
                    try:
                        json.loads(raw_line)
                    except ValueError, TypeError:
                        break
                    new_offset += len(raw_line)
                    continue
                try:
                    obj = json.loads(raw_line)
                except ValueError, TypeError:
                    if has_newline:
                        new_offset += len(raw_line)
                        continue
                    break
                new_offset += len(raw_line)
                if not isinstance(obj, dict):
                    continue
                obj_dict = cast(dict[str, Any], obj)
                raw_message = obj_dict.get("message")
                if not isinstance(raw_message, dict):
                    continue
                message = cast(dict[str, Any], raw_message)
                raw_usage = message.get("usage")
                if not isinstance(raw_usage, dict):
                    continue
                usage = cast(dict[str, Any], raw_usage)
                c0 = _safe_int(usage.get("input_tokens"))
                c1 = _safe_int(usage.get("output_tokens"))
                c2 = _safe_int(usage.get("cache_creation_input_tokens"))
                c3 = _safe_int(usage.get("cache_read_input_tokens"))
                if not (c0 or c1 or c2 or c3):
                    continue
                iso = obj_dict.get("timestamp")
                if not isinstance(iso, str) or not iso:
                    continue
                ts_info = iso_cache.get(iso)
                if ts_info is None:
                    try:
                        local = datetime.fromisoformat(iso).astimezone(local_tz)
                        tsec = local.timestamp()
                    except ValueError, OverflowError, OSError:
                        continue
                    date_key = f"{local.year:04d}-{local.month:02d}-{local.day:02d}"
                    hour_key = f"{date_key}T{local.hour:02d}"
                    ts_info = (date_key, hour_key, tsec)
                    iso_cache[iso] = ts_info
                date_key, hour_key, tsec = ts_info
                model = str(message.get("model") or "unknown")
                if usage.get("speed") == "fast":
                    model = f"{model}[fast]"
                sid = str(obj_dict.get("sessionId") or "unknown")

                day_bucket = daily.get(date_key)
                if day_bucket is None:
                    daily[date_key] = {model: [c0, c1, c2, c3]}
                else:
                    m_bucket = day_bucket.get(model)
                    if m_bucket is None:
                        day_bucket[model] = [c0, c1, c2, c3]
                    else:
                        m_bucket[0] += c0
                        m_bucket[1] += c1
                        m_bucket[2] += c2
                        m_bucket[3] += c3

                h_bucket = hourly.get(hour_key)
                if h_bucket is None:
                    hourly[hour_key] = [c0, c1, c2, c3]
                else:
                    h_bucket[0] += c0
                    h_bucket[1] += c1
                    h_bucket[2] += c2
                    h_bucket[3] += c3

                sess = sessions.get(sid)
                if sess is None:
                    sessions[sid] = {
                        "t": [c0, c1, c2, c3],
                        "models": {model: [c0, c1, c2, c3]},
                        "first": tsec,
                        "last": tsec,
                    }
                else:
                    st = sess["t"]
                    st[0] += c0
                    st[1] += c1
                    st[2] += c2
                    st[3] += c3
                    sm = sess["models"].get(model)
                    if sm is None:
                        sess["models"][model] = [c0, c1, c2, c3]
                    else:
                        sm[0] += c0
                        sm[1] += c1
                        sm[2] += c2
                        sm[3] += c3
                    if tsec < sess["first"]:
                        sess["first"] = tsec
                    if tsec > sess["last"]:
                        sess["last"] = tsec

            if new_offset > 0 and len(head) < min(_HEAD_CHECK_BYTES, new_offset):
                handle.seek(0)
                head = handle.read(min(_HEAD_CHECK_BYTES, new_offset))
            offset = new_offset
    except OSError as error:
        logger.debug("failed to parse %s: %s", path, error)
    return {"offset": offset, "head": head, "agg": agg}


def _merge_aggregates(contributions: list[dict[str, Any]], now: datetime) -> dict[str, Any]:
    daily: dict[str, dict[str, list[int]]] = {}
    hourly: dict[str, list[int]] = {}
    sessions: dict[str, dict[str, Any]] = {}

    for contrib in contributions:
        for date_key, models in contrib["daily"].items():
            bucket = daily.setdefault(date_key, {})
            for model, counts in models.items():
                _add4(bucket.setdefault(model, [0, 0, 0, 0]), counts)
        for hour_key, counts in contrib["hourly"].items():
            _add4(hourly.setdefault(hour_key, [0, 0, 0, 0]), counts)
        for sid, info in contrib["sessions"].items():
            cur = sessions.get(sid)
            if cur is None:
                sessions[sid] = {
                    "t": list(info["t"]),
                    "models": {m: list(c) for m, c in info["models"].items()},
                    "first": info["first"],
                    "last": info["last"],
                }
            else:
                _add4(cur["t"], info["t"])
                for m, c in info["models"].items():
                    _add4(cur["models"].setdefault(m, [0, 0, 0, 0]), c)
                cur["first"] = min(cur["first"], info["first"])
                cur["last"] = max(cur["last"], info["last"])

    day_cutoff = f"{now - timedelta(days=DAILY_RETENTION_DAYS):%Y-%m-%d}"
    hour_cutoff = f"{now - timedelta(days=HOURLY_RETENTION_DAYS):%Y-%m-%dT%H}"
    for key in [k for k in daily if k < day_cutoff]:
        del daily[key]
    for key in [k for k in hourly if k < hour_cutoff]:
        del hourly[key]
    if len(sessions) > 1:
        latest_sid, latest_info = max(sessions.items(), key=lambda kv: kv[1]["last"])
        sessions = {latest_sid: latest_info}
    return {"daily": daily, "hourly": hourly, "sessions": sessions}


def _summarize(agg: dict[str, Any], count_cache_read: bool, week_starts_on: str, now: datetime) -> dict[str, Any]:
    daily: dict[str, dict[str, list[int]]] = agg.get("daily", {})
    hourly: dict[str, list[int]] = agg.get("hourly", {})
    sessions: dict[str, dict[str, Any]] = agg.get("sessions", {})

    def count_sum(c: list[int]) -> int:
        return c[0] + c[1] + c[2] + (c[3] if count_cache_read else 0)

    def date_keys(start: datetime) -> list[str]:
        keys: list[str] = []
        day = start.date()
        last = now.date()
        while day <= last:
            keys.append(f"{day:%Y-%m-%d}")
            day += timedelta(days=1)
        return keys

    day_totals: dict[str, int] = {}
    monthly_totals: dict[str, int] = {}
    for dk, bucket in daily.items():
        total = sum(count_sum(c) for c in bucket.values())
        day_totals[dk] = total
        mk = dk[:7]
        monthly_totals[mk] = monthly_totals.get(mk, 0) + total

    def sum_daily(key: str) -> int:
        return day_totals.get(key, 0)

    def sum_hourly(key: str) -> int:
        counts = hourly.get(key)
        return count_sum(counts) if counts else 0

    def hour_keys(start: datetime, end: datetime) -> list[str]:
        keys: list[str] = []
        cur = start.replace(minute=0, second=0, microsecond=0)
        last = end.replace(minute=0, second=0, microsecond=0)
        while cur <= last:
            keys.append(f"{cur:%Y-%m-%dT%H}")
            cur += timedelta(hours=1)
        return keys

    def month_keys(start: datetime) -> list[str]:
        keys: list[str] = []
        year, month = start.year, start.month
        while (year, month) <= (now.year, now.month):
            keys.append(f"{year:04d}-{month:02d}")
            month += 1
            if month > 12:
                month = 1
                year += 1
        return keys

    def models_in_range(start: datetime) -> list[dict[str, Any]]:
        totals: dict[str, int] = {}
        for dk in date_keys(start):
            for model, counts in daily.get(dk, {}).items():
                val = count_sum(counts)
                if val > 0 and model != "<synthetic>":
                    totals[model] = totals.get(model, 0) + val
        return [{"name": m, "tokens": t} for m, t in sorted(totals.items(), key=lambda kv: kv[1], reverse=True)]

    today_start = now.replace(hour=0, minute=0, second=0, microsecond=0)
    weekday = now.weekday()
    back = (weekday + 1) % 7 if week_starts_on == "sunday" else weekday
    week_start = today_start - timedelta(days=back)
    month_start = today_start.replace(day=1)
    year_start = today_start.replace(month=1, day=1)

    session_total = 0
    session_id: str | None = None
    session_series: list[int] = []
    session_models: list[dict[str, Any]] = []
    if sessions:
        session_id, info = max(sessions.items(), key=lambda kv: kv[1]["last"])
        session_total = count_sum(info["t"])
        first = datetime.fromtimestamp(info["first"], tz=now.tzinfo)
        last = datetime.fromtimestamp(info["last"], tz=now.tzinfo)
        s_start = max(first, now - timedelta(days=14))
        session_series = [sum_hourly(k) for k in hour_keys(s_start, last)]
        raw_models = {m: count_sum(c) for m, c in info.get("models", {}).items()}
        session_models = [
            {"name": m, "tokens": t}
            for m, t in sorted(raw_models.items(), key=lambda kv: kv[1], reverse=True)
            if t > 0 and m != "<synthetic>"
        ]

    totals = {
        "session": session_total,
        "today": sum(sum_daily(k) for k in date_keys(today_start)),
        "week": sum(sum_daily(k) for k in date_keys(week_start)),
        "month": sum(sum_daily(k) for k in date_keys(month_start)),
        "year": sum(sum_daily(k) for k in date_keys(year_start)),
    }
    series_by_period = {
        "session": session_series,
        "today": [sum_hourly(k) for k in hour_keys(today_start, now)],
        "week": [sum_daily(k) for k in date_keys(week_start)],
        "month": [sum_daily(k) for k in date_keys(month_start)],
        "year": [monthly_totals.get(mk, 0) for mk in month_keys(year_start)],
    }
    models_by_period = {
        "session": session_models,
        "today": models_in_range(today_start),
        "week": models_in_range(week_start),
        "month": models_in_range(month_start),
        "year": models_in_range(year_start),
    }
    return {
        "totals": totals,
        "seriesByPeriod": series_by_period,
        "modelsByPeriod": models_by_period,
        "sessionId": session_id or "",
        "scannedAt": int(now.timestamp()),
    }


def _fetch_status_json(url: str) -> dict[str, str]:
    if not is_valid_http_url(url, allow_http_remote=False):
        raise RuntimeError("Invalid status URL")
    request = urllib.request.Request(url, headers={"User-Agent": "yasb-claude-usage-widget"})
    try:
        with urllib.request.urlopen(request, timeout=10, context=_ssl_context()) as response:
            payload = read_bounded_json(response, _MAX_STATUS_BYTES, "Status response too large")
    except (urllib.error.URLError, http.client.HTTPException, OSError, ValueError) as error:
        raise RuntimeError("Status unavailable") from error
    status = payload.get("status") if isinstance(payload, dict) else None
    if not isinstance(status, dict):
        return {"indicator": "unknown", "description": "Status unavailable"}
    status_dict = cast(dict[str, Any], status)
    indicator = str(status_dict.get("indicator") or "none")
    if indicator not in STATUS_LEVELS:
        indicator = "unknown"
    return {"indicator": indicator, "description": str(status_dict.get("description") or "")}


class ClaudeUsageMonitor(QObject):
    """Scans Claude Code local JSONL transcripts with mtime caching and optional status polling."""

    dataChanged = pyqtSignal()
    statusChanged = pyqtSignal()
    settingsChanged = pyqtSignal()
    stateChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._config_dir = ""
        self._scan_interval = 120000
        self._count_cache_read = True
        self._week_starts_on = "monday"
        self._poll_status = False
        self._status_interval = 300000
        self._status_url = DEFAULT_STATUS_URL
        self._active = True

        self._loading = False
        self._error = ""
        self._scan_generation = 0
        self._status_in_flight = False
        self._scan_count = 0
        self._reparse_count = 0

        self._cache_lock = threading.Lock()
        self._config_epoch = 0
        self._file_cache: dict[str, tuple[int, int, dict[str, Any]]] = {}
        self._last_snapshot: tuple[tuple[str, int, int], ...] | None = None
        self._last_summary_key: tuple[int, int, int, int, bool, str] | None = None
        self._cached_agg: dict[str, Any] = {"daily": {}, "hourly": {}, "sessions": {}}

        self._summary: dict[str, Any] = {
            "totals": {"session": 0, "today": 0, "week": 0, "month": 0, "year": 0},
            "seriesByPeriod": {"session": [], "today": [], "week": [], "month": [], "year": []},
            "modelsByPeriod": {"session": [], "today": [], "week": [], "month": [], "year": []},
            "sessionId": "",
            "scannedAt": 0,
        }
        self._cached_summary = self._summary
        self._status_indicator = "unknown"
        self._status_description = ""

        self._scan_timer = QTimer(self)
        self._scan_timer.timeout.connect(self._scan_now)
        self._status_timer = QTimer(self)
        self._status_timer.timeout.connect(self.refreshStatus)
        self._debounce_timer = QTimer(self)
        self._debounce_timer.setSingleShot(True)
        self._debounce_timer.setInterval(0)
        self._debounce_timer.timeout.connect(self._apply_active)

        self._debounce_timer.start()

    def _apply_active(self) -> None:
        if sip.isdeleted(self):
            return
        if not self._active:
            self._scan_timer.stop()
            self._status_timer.stop()
            return
        self._scan_timer.start(max(1000, self._scan_interval))
        self._scan_now()
        if self._poll_status:
            self._status_timer.start(max(5000, self._status_interval))
            self.refreshStatus()
        else:
            self._status_timer.stop()

    def _schedule_apply(self) -> None:
        if self._active:
            self._debounce_timer.start()

    @pyqtProperty(str, notify=settingsChanged)
    def configDir(self) -> str:
        return self._config_dir

    @configDir.setter
    def configDir(self, value: str) -> None:
        if value != self._config_dir:
            with self._cache_lock:
                self._config_dir = value
                self._config_epoch += 1
                self._file_cache.clear()
                self._last_snapshot = None
                self._last_summary_key = None
            self._scan_generation += 1
            self._loading = False
            self.settingsChanged.emit()
            self._schedule_apply()

    @pyqtProperty(int, notify=settingsChanged)
    def scanInterval(self) -> int:
        return self._scan_interval

    @scanInterval.setter
    def scanInterval(self, value: int) -> None:
        clamped = max(1000, int(value))
        if clamped != self._scan_interval:
            self._scan_interval = clamped
            self.settingsChanged.emit()
            if self._active:
                self._scan_timer.start(self._scan_interval)

    @pyqtProperty(bool, notify=settingsChanged)
    def countCacheRead(self) -> bool:
        return self._count_cache_read

    @countCacheRead.setter
    def countCacheRead(self, value: bool) -> None:
        if bool(value) != self._count_cache_read:
            self._count_cache_read = bool(value)
            self.settingsChanged.emit()
            self._resummarize()

    @pyqtProperty(str, notify=settingsChanged)
    def weekStartsOn(self) -> str:
        return self._week_starts_on

    @weekStartsOn.setter
    def weekStartsOn(self, value: str) -> None:
        normalized = "sunday" if value == "sunday" else "monday"
        if normalized != self._week_starts_on:
            self._week_starts_on = normalized
            self.settingsChanged.emit()
            self._resummarize()

    @pyqtProperty(bool, notify=settingsChanged)
    def pollStatus(self) -> bool:
        return self._poll_status

    @pollStatus.setter
    def pollStatus(self, value: bool) -> None:
        if bool(value) != self._poll_status:
            self._poll_status = bool(value)
            self.settingsChanged.emit()
            self._schedule_apply()

    @pyqtProperty(int, notify=settingsChanged)
    def statusInterval(self) -> int:
        return self._status_interval

    @statusInterval.setter
    def statusInterval(self, value: int) -> None:
        clamped = max(5000, int(value))
        if clamped != self._status_interval:
            self._status_interval = clamped
            self.settingsChanged.emit()
            if self._active and self._poll_status:
                self._status_timer.start(self._status_interval)

    @pyqtProperty(str, notify=settingsChanged)
    def statusUrl(self) -> str:
        return self._status_url

    @statusUrl.setter
    def statusUrl(self, value: str) -> None:
        if value != self._status_url:
            self._status_url = value or DEFAULT_STATUS_URL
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
                self._debounce_timer.stop()
                self._scan_timer.stop()
                self._status_timer.stop()
            else:
                self._schedule_apply()

    @qml_property(bool, notify=stateChanged)
    def loading(self) -> bool:
        return self._loading

    @qml_property(str, notify=stateChanged)
    def error(self) -> str:
        return self._error

    @qml_property(int, notify=dataChanged)
    def sessionTokens(self) -> int:
        return int(self._summary["totals"]["session"])

    @qml_property(int, notify=dataChanged)
    def todayTokens(self) -> int:
        return int(self._summary["totals"]["today"])

    @qml_property(int, notify=dataChanged)
    def weekTokens(self) -> int:
        return int(self._summary["totals"]["week"])

    @qml_property(int, notify=dataChanged)
    def monthTokens(self) -> int:
        return int(self._summary["totals"]["month"])

    @qml_property(int, notify=dataChanged)
    def yearTokens(self) -> int:
        return int(self._summary["totals"]["year"])

    @qml_property("QVariant", notify=dataChanged)
    def summary(self) -> dict[str, Any]:
        return self._summary

    @qml_property(str, notify=statusChanged)
    def statusIndicator(self) -> str:
        return self._status_indicator

    @qml_property(str, notify=statusChanged)
    def statusDescription(self) -> str:
        return self._status_description

    @qml_property(int, notify=dataChanged)
    def reparseCount(self) -> int:
        return self._reparse_count

    @qml_property(int, notify=dataChanged)
    def scanCount(self) -> int:
        return self._scan_count

    @pyqtSlot(int, result=str)
    def formatTokens(self, value: int) -> str:
        return format_token_count(value)

    @pyqtSlot()
    def refresh(self) -> None:
        self._scan_now()
        if self._poll_status:
            self.refreshStatus()

    def scan_sync(self) -> dict[str, Any]:
        """Run one mtime-cached incremental scan synchronously (used by workers and local benchmarks)."""
        with self._cache_lock:
            epoch = self._config_epoch
            config_dir = self._config_dir
            count_cache_read = self._count_cache_read
            week_starts_on = self._week_starts_on
            last_snapshot = self._last_snapshot
            last_summary_key = self._last_summary_key
            cached_summary = self._cached_summary
            cached_agg = self._cached_agg
            existing_cache = dict(self._file_cache)

        root = _resolve_claude_dir(config_dir) / "projects"
        now = datetime.now().astimezone()
        cutoff_ns = time.time_ns() - DAILY_RETENTION_DAYS * 86_400_000_000_000
        files = _walk_jsonl(root, cutoff_ns)
        snapshot = tuple(files)
        summary_key = (now.year, now.month, now.day, now.hour, count_cache_read, week_starts_on)

        if snapshot == last_snapshot and last_snapshot is not None:
            if summary_key == last_summary_key:
                return {"summary": cached_summary, "reparsed": 0}
            summary = _summarize(cached_agg, count_cache_read, week_starts_on, now)
            with self._cache_lock:
                if epoch == self._config_epoch and snapshot == self._last_snapshot:
                    self._last_summary_key = summary_key
                    self._cached_summary = summary
            return {"summary": summary, "reparsed": 0}

        reparsed = 0
        new_cache: dict[str, tuple[int, int, dict[str, Any]]] = {}
        contributions: list[dict[str, Any]] = []
        for path, mtime_ns, size in files:
            cached = existing_cache.get(path)
            if cached is not None and cached[0] == mtime_ns and cached[1] == size:
                new_cache[path] = cached
                contributions.append(cached[2]["agg"])
            else:
                parsed = _parse_jsonl_file(path, cached[2] if cached is not None else None)
                new_cache[path] = (mtime_ns, size, parsed)
                contributions.append(parsed["agg"])
                reparsed += 1

        agg = _merge_aggregates(contributions, now)
        summary = _summarize(agg, count_cache_read, week_starts_on, now)
        with self._cache_lock:
            if epoch == self._config_epoch:
                self._file_cache = new_cache
                self._cached_agg = agg
                self._last_snapshot = snapshot
                self._last_summary_key = summary_key
                self._cached_summary = summary
        return {"summary": summary, "reparsed": reparsed}

    def _resummarize(self) -> None:
        with self._cache_lock:
            agg = self._cached_agg
        self._summary = _summarize(agg, self._count_cache_read, self._week_starts_on, datetime.now().astimezone())
        self.dataChanged.emit()

    def _scan_now(self) -> None:
        if self._loading:
            return
        self._loading = True
        self._error = ""
        self._scan_generation += 1
        generation = self._scan_generation
        self.stateChanged.emit()

        run_in_worker(
            self.scan_sync,
            lambda result, error: self._on_scan_done(generation, result, error),
            "Failed to scan Claude usage transcripts",
        )

    def _on_scan_done(self, generation: int, result: object, error: str) -> None:
        if sip.isdeleted(self) or generation != self._scan_generation:
            return
        self._loading = False
        self._error = error
        self._scan_count += 1
        if isinstance(result, dict):
            res_dict = cast(dict[str, Any], result)
            self._summary = res_dict["summary"]
            self._reparse_count += int(res_dict["reparsed"])
        self.stateChanged.emit()
        self.dataChanged.emit()

    @pyqtSlot()
    def refreshStatus(self) -> None:
        if self._status_in_flight:
            return
        self._status_in_flight = True
        url = self._status_url
        run_in_worker(
            lambda: _fetch_status_json(url),
            self._on_status_done,
            "Failed to fetch Claude status",
        )

    def _on_status_done(self, result: object, error: str) -> None:
        if sip.isdeleted(self):
            return
        self._status_in_flight = False
        if not error and isinstance(result, dict):
            res_dict = cast(dict[str, Any], result)
            self._status_indicator = str(res_dict.get("indicator") or "unknown")
            self._status_description = str(res_dict.get("description") or "")
            self.statusChanged.emit()
