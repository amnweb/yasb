import base64
import http.client
import json
import logging
import math
import threading
import time
import urllib.parse
from collections import deque
from dataclasses import dataclass
from typing import Any

from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.http_utils import is_valid_http_parts as _is_valid_http_parts
from core.utils.http_utils import safe_urlsplit
from core.utils.qml import qml_property
from core.utils.worker import run_in_worker

logger = logging.getLogger("libre_monitor")

MIN_INTERVAL_MS = 100
MAX_INTERVAL_MS = 60000
MIN_TIMEOUT_SECS = 0.2
MAX_TIMEOUT_SECS = 30.0
MAX_RESPONSE_BYTES = 1024 * 1024
_RETRYABLE_CONN_ERRORS = (
    http.client.RemoteDisconnected,
    http.client.CannotSendRequest,
    http.client.BadStatusLine,
    ConnectionResetError,
    BrokenPipeError,
)


@dataclass(frozen=True)
class PollOutcome:
    generation: int
    ok: bool
    value: float
    unit: str
    formatted: str
    status: str
    error: str


def _encode_basic_auth(username: str, password: str) -> str:
    if not username:
        return ""
    token = base64.b64encode(f"{username}:{password}".encode()).decode("ascii")
    return f"Basic {token}"


def build_sensor_url(base_url: str, sensor_id: str) -> str:
    """Build the LibreHardwareMonitor sensor endpoint URL from base_url and sensor_id."""
    base = base_url.strip()
    if not base:
        return ""
    parsed = safe_urlsplit(base)
    if parsed is None or not _is_valid_http_parts(parsed):
        return ""
    sid = sensor_id.strip()
    if not sid:
        return base
    query = urllib.parse.parse_qs(parsed.query)
    if "id" in query:
        return base
    encoded_id = urllib.parse.quote(sid, safe="")
    target_path = parsed.path.rstrip("/") or "/Sensor"
    extra = f"action=Get&id={encoded_id}"
    new_query = f"{parsed.query}&{extra}" if parsed.query else extra
    return urllib.parse.urlunsplit((parsed.scheme, parsed.netloc, target_path, new_query, parsed.fragment))


def _parse_payload(payload: dict[str, Any], generation: int) -> PollOutcome:
    if payload.get("result") != "ok":
        status = str(payload.get("status") or "Sensor not found")
        return PollOutcome(generation, False, 0.0, "", "", status, status)
    raw_value = payload.get("value")
    if isinstance(raw_value, bool) or not isinstance(raw_value, (int, float)) or not math.isfinite(raw_value):
        return PollOutcome(generation, False, 0.0, "", "", "Invalid sensor value", "Invalid sensor value")
    formatted = str(payload.get("format") or "")
    parts = formatted.split()
    unit = str(payload.get("unit") or (parts[-1] if len(parts) > 1 else ""))
    return PollOutcome(generation, True, float(raw_value), unit, formatted, "Connected", "")


class _SensorHttpSession:
    """Persistent HTTP/1.1 connection per monitor instance to avoid repeated TCP handshakes."""

    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._conn: http.client.HTTPConnection | None = None
        self._target_key: tuple[str, str, int, float] | None = None

    def close(self) -> None:
        with self._lock:
            self._close_locked()

    def close_if_idle(self) -> None:
        if self._lock.acquire(blocking=False):
            try:
                self._close_locked()
            finally:
                self._lock.release()

    def _close_locked(self) -> None:
        if self._conn is not None:
            try:
                self._conn.close()
            except Exception:
                pass
            self._conn = None
            self._target_key = None

    def _ensure_conn_locked(self, scheme: str, host: str, port: int, timeout: float) -> http.client.HTTPConnection:
        key = (scheme, host, port, timeout)
        if self._conn is None or self._target_key != key:
            self._close_locked()
            conn_cls = http.client.HTTPSConnection if scheme == "https" else http.client.HTTPConnection
            self._conn = conn_cls(host, port, timeout=timeout)
            self._target_key = key
        return self._conn

    def get(self, parsed: urllib.parse.SplitResult, timeout: float, headers: dict[str, str]) -> tuple[int, bytes]:
        scheme = parsed.scheme.lower()
        host = parsed.hostname or ""
        port = parsed.port or (443 if scheme == "https" else 80)
        request_target = parsed.path or "/"
        if parsed.query:
            request_target = f"{request_target}?{parsed.query}"

        with self._lock:
            conn = self._ensure_conn_locked(scheme, host, port, timeout)
            reused = conn.sock is not None
            try:
                conn.request("GET", request_target, headers=headers)
                resp = conn.getresponse()
                body = resp.read(MAX_RESPONSE_BYTES + 1)
            except _RETRYABLE_CONN_ERRORS:
                if not reused:
                    self._close_locked()
                    raise
                self._close_locked()
                conn = self._ensure_conn_locked(scheme, host, port, timeout)
                conn.request("GET", request_target, headers=headers)
                resp = conn.getresponse()
                body = resp.read(MAX_RESPONSE_BYTES + 1)
            except Exception:
                self._close_locked()
                raise

            if len(body) > MAX_RESPONSE_BYTES or resp.will_close:
                self._close_locked()
            return resp.status, body


def fetch_sensor(
    url: str,
    timeout: float,
    username: str,
    password: str,
    generation: int,
    session: _SensorHttpSession | None = None,
    auth_header: str | None = None,
) -> PollOutcome:
    """Fetch and parse a LibreHardwareMonitor sensor JSON payload off the GUI thread."""
    parsed = safe_urlsplit(url.strip())
    if parsed is None or not _is_valid_http_parts(parsed):
        return PollOutcome(generation, False, 0.0, "", "", "Invalid URL", "URL must use http or https")

    headers: dict[str, str] = {"Accept": "application/json", "Connection": "keep-alive"}
    auth = _encode_basic_auth(username, password) if auth_header is None else auth_header
    if auth:
        headers["Authorization"] = auth

    active_session = session or _SensorHttpSession()
    try:
        status_code, raw_bytes = active_session.get(parsed, timeout, headers)
        if len(raw_bytes) > MAX_RESPONSE_BYTES:
            return PollOutcome(generation, False, 0.0, "", "", "Response too large", "Response exceeds 1 MiB limit")
        if status_code == 401:
            return PollOutcome(generation, False, 0.0, "", "", "Auth failed", "HTTP 401 Unauthorized")
        if status_code >= 400:
            msg = f"HTTP {status_code}"
            return PollOutcome(generation, False, 0.0, "", "", msg, msg)
        payload = json.loads(raw_bytes.decode("utf-8", errors="replace"))
        if not isinstance(payload, dict):
            return PollOutcome(generation, False, 0.0, "", "", "Invalid JSON payload", "Invalid JSON payload")
        return _parse_payload(payload, generation)
    except (http.client.HTTPException, TimeoutError, OSError) as exc:
        return PollOutcome(generation, False, 0.0, "", "", "Connection error", str(exc))
    except json.JSONDecodeError as exc:
        return PollOutcome(generation, False, 0.0, "", "", "Invalid JSON", str(exc))
    finally:
        if session is None:
            active_session.close()


class LibreHardwareMonitor(QObject):
    """Non-blocking, interval-gated LibreHardwareMonitor JSON sensor poller."""

    dataChanged = pyqtSignal()
    settingsChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._url = "http://localhost:8085"
        self._sensor_id = ""
        self._update_interval = 2000
        self._timeout = 3.0
        self._username = ""
        self._password = ""
        self._auth_header = ""
        self._history_size = 60

        self._connected = False
        self._loading = False
        self._value = 0.0
        self._unit = ""
        self._formatted = ""
        self._status = "Waiting..."
        self._error = ""
        self._history: deque[float] = deque(maxlen=self._history_size)
        self._min_value: float | None = None
        self._max_value: float | None = None

        self._in_flight = False
        self._last_poll_at = 0.0
        self._generation = 0
        self._stopped = threading.Event()
        self._session = _SensorHttpSession()

        self._start_timer = QTimer(self)
        self._start_timer.setSingleShot(True)
        self._start_timer.setInterval(0)
        self._start_timer.timeout.connect(self._on_start_or_reconfigure)

        self._poll_timer = QTimer(self)
        self._poll_timer.setSingleShot(True)
        self._poll_timer.timeout.connect(self.poll)

        stopped = self._stopped
        session = self._session
        self.destroyed.connect(lambda *_: (stopped.set(), session.close_if_idle()))
        self._start_timer.start()

    def _get_url(self) -> str:
        return self._url

    def _set_url(self, value: str) -> None:
        if value == self._url:
            return
        self._url = value
        self._session.close()
        self._reset_series()
        self.settingsChanged.emit()
        self._schedule_reconfigure()

    url = pyqtProperty(str, _get_url, _set_url, notify=settingsChanged)

    def _get_sensor_id(self) -> str:
        return self._sensor_id

    def _set_sensor_id(self, value: str) -> None:
        if value == self._sensor_id:
            return
        self._sensor_id = value
        self._reset_series()
        self.settingsChanged.emit()
        self._schedule_reconfigure()

    sensorId = pyqtProperty(str, _get_sensor_id, _set_sensor_id, notify=settingsChanged)

    def _get_update_interval(self) -> int:
        return self._update_interval

    def _set_update_interval(self, value: int) -> None:
        clamped = max(MIN_INTERVAL_MS, min(int(value), MAX_INTERVAL_MS))
        if clamped == self._update_interval:
            return
        self._update_interval = clamped
        self.settingsChanged.emit()
        if self._poll_timer.isActive():
            self._poll_timer.start(self._update_interval)

    updateInterval = pyqtProperty(int, _get_update_interval, _set_update_interval, notify=settingsChanged)

    def _get_timeout(self) -> float:
        return self._timeout

    def _set_timeout(self, value: float) -> None:
        numeric = float(value)
        if not math.isfinite(numeric):
            return
        clamped = max(MIN_TIMEOUT_SECS, min(numeric, MAX_TIMEOUT_SECS))
        if clamped == self._timeout:
            return
        self._timeout = clamped
        self.settingsChanged.emit()

    timeout = pyqtProperty(float, _get_timeout, _set_timeout, notify=settingsChanged)

    def _get_username(self) -> str:
        return self._username

    def _set_username(self, value: str) -> None:
        if value != self._username:
            self._username = value
            self._auth_header = _encode_basic_auth(self._username, self._password)
            self.settingsChanged.emit()

    username = pyqtProperty(str, _get_username, _set_username, notify=settingsChanged)

    def _get_password(self) -> str:
        return self._password

    def _set_password(self, value: str) -> None:
        if value != self._password:
            self._password = value
            self._auth_header = _encode_basic_auth(self._username, self._password)
            self.settingsChanged.emit()

    password = pyqtProperty(str, _get_password, _set_password, notify=settingsChanged)

    def _get_history_size(self) -> int:
        return self._history_size

    def _set_history_size(self, value: int) -> None:
        clamped = max(1, min(int(value), 5000))
        if clamped == self._history_size:
            return
        self._history_size = clamped
        self._history = deque(self._history, maxlen=clamped)
        self.settingsChanged.emit()
        self.dataChanged.emit()

    historySize = pyqtProperty(int, _get_history_size, _set_history_size, notify=settingsChanged)

    @qml_property(bool, notify=dataChanged)
    def connected(self) -> bool:
        return self._connected

    @qml_property(bool, notify=dataChanged)
    def loading(self) -> bool:
        return self._loading

    @qml_property(float, notify=dataChanged)
    def value(self) -> float:
        return self._value

    @qml_property(str, notify=dataChanged)
    def unit(self) -> str:
        return self._unit

    @qml_property(str, notify=dataChanged)
    def formatted(self) -> str:
        return self._formatted

    @qml_property(float, notify=dataChanged)
    def minValue(self) -> float:
        return 0.0 if self._min_value is None else self._min_value

    @qml_property(float, notify=dataChanged)
    def maxValue(self) -> float:
        return 0.0 if self._max_value is None else self._max_value

    @qml_property(str, notify=dataChanged)
    def status(self) -> str:
        return self._status

    @qml_property(str, notify=dataChanged)
    def error(self) -> str:
        return self._error

    @qml_property(int, notify=dataChanged)
    def historyCount(self) -> int:
        return len(self._history)

    @qml_property("QVariantList", notify=dataChanged)
    def history(self) -> list[float]:
        return list(self._history)

    @qml_property("QVariantMap", notify=dataChanged)
    def data(self) -> dict[str, Any]:
        return {
            "value": self._value,
            "unit": self._unit,
            "min": self.minValue,
            "max": self.maxValue,
            "format": self._formatted,
            "status": self._status,
            "connected": self._connected,
            "error": self._error,
        }

    def _reset_series(self) -> None:
        self._generation += 1
        self._last_poll_at = 0.0
        self._poll_timer.stop()
        self._history.clear()
        self._min_value = None
        self._max_value = None
        self._connected = False
        self._value = 0.0
        self._unit = ""
        self._formatted = ""
        self._error = ""
        self._status = "Waiting..."
        self.dataChanged.emit()

    def _schedule_reconfigure(self) -> None:
        if not self._stopped.is_set():
            self._start_timer.start()

    @pyqtSlot()
    def _on_start_or_reconfigure(self) -> None:
        self._start_poll(force=True)

    @pyqtSlot()
    def poll(self) -> None:
        """Interval-gated poll; skips if in-flight or elapsed time is shorter than updateInterval."""
        self._start_poll(force=False)

    @pyqtSlot()
    def refresh(self) -> None:
        """Trigger an immediate poll unless a request is already in flight."""
        self._start_poll(force=True)

    def _start_poll(self, *, force: bool) -> None:
        if self._stopped.is_set() or self._in_flight:
            return
        if not self._url.strip():
            self._poll_timer.stop()
            return
        target = build_sensor_url(self._url, self._sensor_id)
        if not target:
            self._poll_timer.stop()
            self._connected = False
            self._status = "Invalid URL"
            self._error = "URL must use http or https"
            self.dataChanged.emit()
            return
        now = time.monotonic()
        elapsed_ms = (now - self._last_poll_at) * 1000.0
        if not force and self._last_poll_at > 0.0 and elapsed_ms < self._update_interval:
            remaining = max(1, int(self._update_interval - elapsed_ms))
            self._poll_timer.start(remaining)
            return

        self._poll_timer.stop()
        self._in_flight = True
        self._loading = True
        self._last_poll_at = now
        self.dataChanged.emit()

        generation = self._generation
        timeout = self._timeout
        username = self._username
        password = self._password
        auth_header = self._auth_header
        session = self._session
        run_in_worker(
            lambda: fetch_sensor(target, timeout, username, password, generation, session, auth_header),
            lambda res, err: self._on_response(res, err, generation),
            "Could not poll LibreHardwareMonitor.",
        )

    def _on_response(self, result: object, error: str, generation: int | None = None) -> None:
        self._in_flight = False
        if self._stopped.is_set():
            self._session.close()
            return
        self._loading = False
        self._last_poll_at = time.monotonic()

        outcome_gen = result.generation if isinstance(result, PollOutcome) else generation
        if outcome_gen is not None and outcome_gen != self._generation:
            self._start_poll(force=True)
            return

        self._poll_timer.start(self._update_interval)

        if isinstance(result, PollOutcome):
            self._connected = result.ok
            self._status = result.status
            self._error = result.error
            if result.ok:
                self._value = result.value
                self._unit = result.unit
                self._formatted = result.formatted
                self._history.append(result.value)
                self._min_value = result.value if self._min_value is None else min(self._min_value, result.value)
                self._max_value = result.value if self._max_value is None else max(self._max_value, result.value)
        else:
            self._connected = False
            self._status = "Connection error"
            self._error = error or "Connection error"

        self.dataChanged.emit()
