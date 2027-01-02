"""Shared helpers for batched, atomic JSON list persistence under YASB's app data folder."""

import json
import logging
import os
from collections.abc import Callable
from pathlib import Path
from typing import Any

from PyQt6.QtCore import QObject, QTimer, QUrl

from core.utils.system import app_data_path

logger = logging.getLogger(__name__)


def resolve_data_path(raw_path: str, default_relative: str) -> Path:
    """Resolve a user-supplied data file path or fall back to app_data_path(default_relative)."""
    cleaned = raw_path.strip()
    if not cleaned:
        return app_data_path(default_relative)
    url = QUrl(cleaned)
    if url.isLocalFile():
        cleaned = url.toLocalFile()
    expanded = os.path.expanduser(os.path.expandvars(cleaned))
    candidate = Path(expanded)
    if candidate.is_absolute():
        return candidate
    return app_data_path(expanded)


def coerce_str(value: object, default: str = "") -> str:
    """Convert a JSON scalar value to str without turning None into 'None'."""
    if value is None:
        return default
    if isinstance(value, str):
        return value
    return str(value)


def coerce_positive_int(value: object, seen: set[int], fallback: int) -> int:
    """Return value if it is an unseen positive int (excluding bool), otherwise fallback."""
    if isinstance(value, int) and not isinstance(value, bool) and value > 0 and value not in seen:
        chosen = value
    else:
        chosen = fallback
    seen.add(chosen)
    return chosen


def load_json_list(path: Path) -> list[dict[str, Any]]:
    """Load a JSON array of objects from path, returning an empty list on missing or invalid data."""
    if not path.is_file():
        return []
    try:
        with path.open("r", encoding="utf-8-sig") as handle:
            raw = json.load(handle)
    except (OSError, ValueError) as exc:
        logger.warning("Could not read %s: %s", path, exc)
        return []
    if not isinstance(raw, list):
        return []
    return [item for item in raw if isinstance(item, dict)]


def atomic_write_json(path: Path, data: object) -> bool:
    """Write data as UTF-8 JSON atomically using a sibling temporary file."""
    temp = path.with_name(f"{path.name}.tmp")
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        with temp.open("w", encoding="utf-8", newline="") as handle:
            json.dump(data, handle, indent=2, ensure_ascii=False)
        temp.replace(path)
    except (OSError, TypeError, ValueError) as exc:
        logger.error("Could not write %s: %s", path, exc)
        temp.unlink(missing_ok=True)
        return False
    return True


class BatchedJsonWriter:
    """Coalesces bursts of mutations into a single atomic disk write on the next event-loop tick."""

    def __init__(self, parent: QObject, write_fn: Callable[[], bool]) -> None:
        self._write_fn = write_fn
        self._dirty = False
        self._timer = QTimer(parent)
        self._timer.setSingleShot(True)
        self._timer.setInterval(0)
        self._timer.timeout.connect(self.flush)

    def mark_dirty(self) -> None:
        """Schedule a write on the next event-loop pass if not already scheduled."""
        self._dirty = True
        if not self._timer.isActive():
            self._timer.start()

    def cancel(self) -> None:
        """Discard any pending scheduled write without writing to disk."""
        self._dirty = False
        self._timer.stop()

    def flush(self) -> None:
        """Immediately persist pending changes if dirty."""
        self._timer.stop()
        if not self._dirty:
            return
        if self._write_fn():
            self._dirty = False
