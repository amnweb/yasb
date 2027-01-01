"""Local Codex CLI session token usage reader with mtime caching."""

import json
import logging
import math
import os
import threading
import time
from collections import defaultdict
from datetime import date, datetime, timedelta, tzinfo
from pathlib import Path
from typing import Any, cast

from PyQt6 import sip
from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.qml import qml_property
from core.utils.worker import run_in_worker

logger = logging.getLogger("codex_usage")

_TOKEN_FIELDS = ("input_tokens", "cached_input_tokens", "output_tokens", "reasoning_output_tokens", "total_tokens")
DAILY_RETENTION_DAYS = 400
_HEAD_CHECK_BYTES = 256


def format_token_count(value: int) -> str:
    if value < 1000:
        return str(max(0, value))
    if value < 1_000_000:
        return f"{value / 1000:.1f}K"
    if value < 1_000_000_000:
        return f"{value / 1_000_000:.1f}M"
    return f"{value / 1_000_000_000:.1f}B"


def _resolve_codex_home(configured: str) -> Path:
    raw = configured.strip() or os.environ.get("CODEX_HOME", "").strip()
    if raw:
        return Path(os.path.expandvars(os.path.expanduser(raw)))
    return Path.home() / ".codex"


def _walk_jsonl(roots: tuple[Path, ...], cutoff_ns: int) -> list[tuple[str, int, int]]:
    found: list[tuple[str, int, int]] = []
    stack = [str(root) for root in roots if root.is_dir()]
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


def _event_date(timestamp: object, local_tz: tzinfo | None, cache: dict[str, str]) -> str | None:
    if not isinstance(timestamp, str) or not timestamp:
        return None
    cached = cache.get(timestamp)
    if cached is not None:
        return cached
    try:
        local = datetime.fromisoformat(timestamp).astimezone(local_tz)
    except ValueError, OverflowError, OSError:
        return None
    day_key = f"{local.year:04d}-{local.month:02d}-{local.day:02d}"
    cache[timestamp] = day_key
    return day_key


def _parse_codex_file(path: str, cached: dict[str, Any] | None = None) -> dict[str, Any]:
    offset = 0
    head = b""
    current_model = "Codex"
    previous: dict[str, int] = {}
    daily: defaultdict[str, int] = defaultdict(int)
    model_daily: defaultdict[str, defaultdict[str, int]] = defaultdict(lambda: defaultdict(int))
    local_tz = datetime.now().astimezone().tzinfo
    date_cache: dict[str, str] = {}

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
                        current_model = str(cached["current_model"])
                        previous = dict(cached["previous"])
                        for day, count in cached["daily"].items():
                            daily[day] = count
                        for day, models in cached["model_daily"].items():
                            for model_name, count in models.items():
                                model_daily[day][model_name] = count

            handle.seek(offset)
            new_offset = offset
            while raw_line := handle.readline():
                has_newline = raw_line.endswith(b"\n")
                if (
                    b"token_count" not in raw_line
                    and b"session_meta" not in raw_line
                    and b"turn_context" not in raw_line
                ):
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
                    event = json.loads(raw_line)
                except ValueError, TypeError:
                    if has_newline:
                        new_offset += len(raw_line)
                        continue
                    break
                new_offset += len(raw_line)
                if not isinstance(event, dict):
                    continue
                ev = cast(dict[str, Any], event)
                payload = ev.get("payload")
                if not isinstance(payload, dict):
                    continue
                payload_dict = cast(dict[str, Any], payload)
                if ev.get("type") in {"session_meta", "turn_context"}:
                    model = payload_dict.get("model")
                    if isinstance(model, str) and model.strip():
                        current_model = model.strip()
                    continue
                if payload_dict.get("type") != "token_count":
                    continue
                info = payload_dict.get("info")
                if not isinstance(info, dict):
                    continue
                info_dict = cast(dict[str, Any], info)
                total_usage = info_dict.get("total_token_usage")
                if not isinstance(total_usage, dict):
                    continue
                usage_dict = cast(dict[str, Any], total_usage)
                event_day = _event_date(ev.get("timestamp"), local_tz, date_cache)
                if event_day is None:
                    continue
                token_delta = 0
                for field in _TOKEN_FIELDS:
                    raw_val = usage_dict.get(field)
                    if isinstance(raw_val, bool) or not isinstance(raw_val, (int, float)):
                        continue
                    if isinstance(raw_val, float) and not math.isfinite(raw_val):
                        continue
                    current = max(0, int(raw_val))
                    field_delta = current if field not in previous else max(0, current - previous[field])
                    previous[field] = current
                    if field == "total_tokens":
                        token_delta = field_delta
                if token_delta <= 0:
                    continue
                daily[event_day] += token_delta
                model_daily[event_day][current_model] += token_delta

            if new_offset > 0 and len(head) < min(_HEAD_CHECK_BYTES, new_offset):
                handle.seek(0)
                head = handle.read(min(_HEAD_CHECK_BYTES, new_offset))
            offset = new_offset
    except OSError as error:
        logger.debug("failed to parse Codex session %s: %s", path, error)

    return {
        "offset": offset,
        "head": head,
        "current_model": current_model,
        "previous": previous,
        "daily": dict(daily),
        "model_daily": {day: dict(vals) for day, vals in model_daily.items()},
    }


def _summarize_codex(contributions: list[dict[str, Any]], now: datetime) -> dict[str, Any]:
    daily: defaultdict[str, int] = defaultdict(int)
    model_daily: defaultdict[str, defaultdict[str, int]] = defaultdict(lambda: defaultdict(int))
    for parsed in contributions:
        for day, count in parsed["daily"].items():
            daily[day] += count
        for day, values in parsed["model_daily"].items():
            for model, count in values.items():
                model_daily[day][model] += count

    today = now.date()
    parsed_days = {day: date.fromisoformat(day) for day in daily}
    periods = {
        name: sum(
            count for day, count in daily.items() if (today - timedelta(days=days - 1)) <= parsed_days[day] <= today
        )
        for name, days in (("today", 1), ("week", 7), ("month", 30), ("year", 365))
    }

    month_cutoff = today - timedelta(days=29)
    models_totals: defaultdict[str, int] = defaultdict(int)
    for day, values in model_daily.items():
        d = parsed_days.get(day) or date.fromisoformat(day)
        if month_cutoff <= d <= today:
            for model, count in values.items():
                models_totals[model] += count

    year_cutoff = today - timedelta(days=364)
    daily_year = sorted(
        ((day, count) for day, count in daily.items() if year_cutoff <= parsed_days[day] <= today),
        key=lambda item: item[0],
    )
    return {
        "periods": periods,
        "daily": [{"date": day, "tokens": count} for day, count in daily_year],
        "historyStart": daily_year[0][0] if daily_year else today.isoformat(),
        "models": [
            {"name": model, "tokens": count}
            for model, count in sorted(models_totals.items(), key=lambda item: item[1], reverse=True)[:5]
        ],
        "scannedAt": int(now.timestamp()),
    }


class CodexUsageMonitor(QObject):
    """Scans Codex CLI local JSONL session transcripts off the GUI thread with mtime caching."""

    dataChanged = pyqtSignal()
    settingsChanged = pyqtSignal()
    stateChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._codex_home = ""
        self._scan_interval = 60000
        self._active = True

        self._loading = False
        self._error = ""
        self._scan_generation = 0
        self._scan_count = 0
        self._reparse_count = 0

        self._cache_lock = threading.Lock()
        self._config_epoch = 0
        self._file_cache: dict[str, tuple[int, int, dict[str, Any]]] = {}
        self._last_snapshot: tuple[tuple[str, int, int], ...] | None = None
        self._last_summary_date: date | None = None
        self._cached_summary: dict[str, Any] = {
            "periods": {"today": 0, "week": 0, "month": 0, "year": 0},
            "daily": [],
            "historyStart": datetime.now().date().isoformat(),
            "models": [],
            "scannedAt": 0,
        }

        self._scan_timer = QTimer(self)
        self._scan_timer.timeout.connect(self.refresh)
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
            return
        self._scan_timer.start(max(1000, self._scan_interval))
        self.refresh()

    @pyqtProperty(str, notify=settingsChanged)
    def codexHome(self) -> str:
        return self._codex_home

    @codexHome.setter
    def codexHome(self, value: str) -> None:
        if value != self._codex_home:
            with self._cache_lock:
                self._codex_home = value
                self._config_epoch += 1
                self._file_cache.clear()
                self._last_snapshot = None
                self._last_summary_date = None
            self._scan_generation += 1
            self._loading = False
            self.settingsChanged.emit()
            if self._active:
                self._debounce_timer.start()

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
            else:
                self._debounce_timer.start()

    @qml_property(bool, notify=stateChanged)
    def loading(self) -> bool:
        return self._loading

    @qml_property(str, notify=stateChanged)
    def error(self) -> str:
        return self._error

    @qml_property(int, notify=dataChanged)
    def todayTokens(self) -> int:
        return int(self._cached_summary["periods"]["today"])

    @qml_property(int, notify=dataChanged)
    def weekTokens(self) -> int:
        return int(self._cached_summary["periods"]["week"])

    @qml_property(int, notify=dataChanged)
    def monthTokens(self) -> int:
        return int(self._cached_summary["periods"]["month"])

    @qml_property(int, notify=dataChanged)
    def yearTokens(self) -> int:
        return int(self._cached_summary["periods"]["year"])

    @qml_property(str, notify=dataChanged)
    def historyStart(self) -> str:
        return str(self._cached_summary["historyStart"])

    @qml_property("QVariant", notify=dataChanged)
    def dailyUsage(self) -> list[dict[str, Any]]:
        return list(self._cached_summary["daily"])

    @qml_property("QVariant", notify=dataChanged)
    def models(self) -> list[dict[str, Any]]:
        return list(self._cached_summary["models"])

    @qml_property("QVariant", notify=dataChanged)
    def summary(self) -> dict[str, Any]:
        return self._cached_summary

    @qml_property(int, notify=dataChanged)
    def reparseCount(self) -> int:
        return self._reparse_count

    @qml_property(int, notify=dataChanged)
    def scanCount(self) -> int:
        return self._scan_count

    @pyqtSlot(int, result=str)
    def formatTokens(self, value: int) -> str:
        return format_token_count(value)

    def scan_sync(self) -> dict[str, Any]:
        """Run one mtime-cached incremental scan synchronously."""
        with self._cache_lock:
            epoch = self._config_epoch
            codex_home = self._codex_home
            last_snapshot = self._last_snapshot
            last_summary_date = self._last_summary_date
            cached_summary = self._cached_summary
            existing_cache = dict(self._file_cache)

        home = _resolve_codex_home(codex_home)
        cutoff_ns = time.time_ns() - DAILY_RETENTION_DAYS * 86_400_000_000_000
        files = _walk_jsonl((home / "sessions", home / "archived_sessions"), cutoff_ns)
        snapshot = tuple(files)
        now = datetime.now().astimezone()
        today = now.date()

        if snapshot == last_snapshot and last_snapshot is not None:
            if today == last_summary_date:
                return {"summary": cached_summary, "reparsed": 0}
            summary = _summarize_codex([entry[2] for entry in existing_cache.values()], now)
            with self._cache_lock:
                if epoch == self._config_epoch and snapshot == self._last_snapshot:
                    self._last_summary_date = today
                    self._cached_summary = summary
            return {"summary": summary, "reparsed": 0}

        reparsed = 0
        new_cache: dict[str, tuple[int, int, dict[str, Any]]] = {}
        contributions: list[dict[str, Any]] = []
        for path, mtime_ns, size in files:
            cached = existing_cache.get(path)
            if cached is not None and cached[0] == mtime_ns and cached[1] == size:
                new_cache[path] = cached
                contributions.append(cached[2])
            else:
                parsed = _parse_codex_file(path, cached[2] if cached is not None else None)
                new_cache[path] = (mtime_ns, size, parsed)
                contributions.append(parsed)
                reparsed += 1

        summary = _summarize_codex(contributions, now)
        with self._cache_lock:
            if epoch == self._config_epoch:
                self._file_cache = new_cache
                self._last_snapshot = snapshot
                self._last_summary_date = today
                self._cached_summary = summary
        return {"summary": summary, "reparsed": reparsed}

    @pyqtSlot()
    def refresh(self) -> None:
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
            "Failed to scan Codex usage sessions",
        )

    def _on_scan_done(self, generation: int, result: object, error: str) -> None:
        if sip.isdeleted(self) or generation != self._scan_generation:
            return
        self._loading = False
        self._error = error
        self._scan_count += 1
        if isinstance(result, dict):
            res_dict = cast(dict[str, Any], result)
            self._cached_summary = res_dict["summary"]
            self._reparse_count += int(res_dict["reparsed"])
        self.stateChanged.emit()
        self.dataChanged.emit()
