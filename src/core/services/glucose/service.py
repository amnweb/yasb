"""Nightscout continuous glucose monitor service."""

import hashlib
import http.client
import logging
import os
import urllib.error
import urllib.request
from datetime import UTC, datetime
from typing import Any, cast

from PyQt6 import sip
from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.http_utils import is_valid_http_url, read_bounded_json
from core.utils.http_utils import ssl_context as _ssl_context
from core.utils.qml import qml_property
from core.utils.shell_utils import shell_open
from core.utils.worker import run_in_worker

logger = logging.getLogger("glucose")

_MAX_RESPONSE_BYTES = 1024 * 1024


def _convert_sgv(value: float, units: str) -> tuple[str, float]:
    if units == "mg/dl":
        rounded = round(value)
        return str(rounded), float(rounded)
    mmol = value / 18.0
    return f"{mmol:.1f}", round(mmol, 1)


def _fetch_nightscout(host: str, secret: str, timeout: int) -> dict[str, Any]:
    if not is_valid_http_url(host):
        raise RuntimeError("Invalid Nightscout host URL")
    secret_hash = hashlib.sha1(secret.encode("utf-8")).hexdigest()
    url = f"{host.rstrip('/')}/api/v1/entries/current.json?secret={secret_hash}"
    request = urllib.request.Request(url, headers={"User-Agent": "YASB-Glucose-Monitor"})
    try:
        with urllib.request.urlopen(request, timeout=timeout, context=_ssl_context()) as response:
            if response.status != 200:
                raise RuntimeError(f"HTTP {response.status}")
            payload = read_bounded_json(response, _MAX_RESPONSE_BYTES)
    except (OSError, ValueError, http.client.HTTPException) as err:
        raise RuntimeError("Connection error") from err

    if not isinstance(payload, list) or not payload or not isinstance(payload[0], dict):
        raise RuntimeError("Invalid Nightscout response")
    entry = cast(dict[str, Any], payload[0])
    try:
        return {
            "sgv": float(entry["sgv"]),
            "delta": float(entry.get("delta", 0.0)),
            "dateString": str(entry["dateString"]),
            "direction": str(entry.get("direction", "Flat")),
        }
    except (KeyError, TypeError, ValueError, OverflowError) as err:
        raise RuntimeError("Invalid Nightscout response") from err


class GlucoseService(QObject):
    """Fetches Nightscout SGV readings off the GUI thread using a cached SSLContext."""

    dataChanged = pyqtSignal()
    settingsChanged = pyqtSignal()
    stateChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._host = ""
        self._secret = ""
        self._secret_env_name = ""
        self._units = "mmol/l"
        self._min_range = 4.0
        self._max_range = 9.0
        self._update_interval = 60000
        self._timeout = 10
        self._notify_on_error = False
        self._active = True

        self._loading = False
        self._error = ""
        self._generation = 0
        self._has_data = False
        self._raw_sgv = 0.0
        self._raw_delta = 0.0
        self._sgv = ""
        self._sgv_delta = ""
        self._sgv_value = 0.0
        self._direction = ""
        self._delta_minutes = 0
        self._date_string = ""
        self._in_range = False

        self._timer = QTimer(self)
        self._timer.timeout.connect(self.refresh)
        self._debounce = QTimer(self)
        self._debounce.setSingleShot(True)
        self._debounce.setInterval(0)
        self._debounce.timeout.connect(self._apply_active)

        self._debounce.start()

    def _effective_secret(self) -> str:
        if self._secret == "env":
            return os.getenv(self._secret_env_name, "").strip() if self._secret_env_name else ""
        return self._secret.strip()

    def _apply_active(self) -> None:
        if sip.isdeleted(self):
            return
        if not self._active:
            self._timer.stop()
            return
        if not self._host or not self._effective_secret():
            self._timer.stop()
            self.refresh()
            return
        self._timer.start(max(10000, self._update_interval))
        self.refresh()

    def _schedule_apply(self) -> None:
        if self._active:
            self._debounce.start()

    def _recompute_display(self) -> None:
        if not self._has_data:
            return
        self._sgv, self._sgv_value = _convert_sgv(self._raw_sgv, self._units)
        self._sgv_delta, _ = _convert_sgv(self._raw_delta, self._units)
        self._in_range = self._min_range <= self._sgv_value <= self._max_range
        self.dataChanged.emit()

    @pyqtProperty(str, notify=settingsChanged)
    def host(self) -> str:
        return self._host

    @host.setter
    def host(self, value: str) -> None:
        cleaned = value.strip().rstrip("/")
        if cleaned != self._host:
            self._host = cleaned
            self._generation += 1
            self._loading = False
            self.settingsChanged.emit()
            self._schedule_apply()

    @pyqtProperty(str, notify=settingsChanged)
    def secret(self) -> str:
        return self._secret

    @secret.setter
    def secret(self, value: str) -> None:
        if value != self._secret:
            self._secret = value
            self._generation += 1
            self._loading = False
            self.settingsChanged.emit()
            self._schedule_apply()

    @pyqtProperty(str, notify=settingsChanged)
    def secretEnvName(self) -> str:
        return self._secret_env_name

    @secretEnvName.setter
    def secretEnvName(self, value: str) -> None:
        if value != self._secret_env_name:
            self._secret_env_name = value
            self._generation += 1
            self._loading = False
            self.settingsChanged.emit()
            self._schedule_apply()

    @pyqtProperty(str, notify=settingsChanged)
    def units(self) -> str:
        return self._units

    @units.setter
    def units(self, value: str) -> None:
        normalized = "mg/dl" if value == "mg/dl" else "mmol/l"
        if normalized != self._units:
            self._units = normalized
            self.settingsChanged.emit()
            self._recompute_display()

    @pyqtProperty(float, notify=settingsChanged)
    def minRange(self) -> float:
        return self._min_range

    @minRange.setter
    def minRange(self, value: float) -> None:
        if float(value) != self._min_range:
            self._min_range = float(value)
            self.settingsChanged.emit()
            self._recompute_display()

    @pyqtProperty(float, notify=settingsChanged)
    def maxRange(self) -> float:
        return self._max_range

    @maxRange.setter
    def maxRange(self, value: float) -> None:
        if float(value) != self._max_range:
            self._max_range = float(value)
            self.settingsChanged.emit()
            self._recompute_display()

    @pyqtProperty(int, notify=settingsChanged)
    def updateInterval(self) -> int:
        return self._update_interval

    @updateInterval.setter
    def updateInterval(self, value: int) -> None:
        clamped = max(10000, int(value))
        if clamped != self._update_interval:
            self._update_interval = clamped
            self.settingsChanged.emit()
            if self._active:
                self._timer.start(self._update_interval)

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
    def notifyOnError(self) -> bool:
        return self._notify_on_error

    @notifyOnError.setter
    def notifyOnError(self, value: bool) -> None:
        if bool(value) != self._notify_on_error:
            self._notify_on_error = bool(value)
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

    @qml_property(bool, notify=stateChanged)
    def loading(self) -> bool:
        return self._loading

    @qml_property(str, notify=stateChanged)
    def error(self) -> str:
        return self._error

    @qml_property(bool, notify=dataChanged)
    def hasData(self) -> bool:
        return self._has_data

    @qml_property(str, notify=dataChanged)
    def sgv(self) -> str:
        return self._sgv

    @qml_property(str, notify=dataChanged)
    def sgvDelta(self) -> str:
        return self._sgv_delta

    @qml_property(float, notify=dataChanged)
    def sgvValue(self) -> float:
        return self._sgv_value

    @qml_property(str, notify=dataChanged)
    def direction(self) -> str:
        return self._direction

    @qml_property(int, notify=dataChanged)
    def deltaMinutes(self) -> int:
        return self._delta_minutes

    @qml_property(bool, notify=dataChanged)
    def inRange(self) -> bool:
        return self._in_range

    @qml_property(str, notify=dataChanged)
    def dateString(self) -> str:
        return self._date_string

    @pyqtSlot()
    def openCgm(self) -> None:
        if is_valid_http_url(self._host):
            shell_open(self._host)

    @pyqtSlot()
    def refresh(self) -> None:
        secret = self._effective_secret()
        if not self._host:
            self._error = "Missing Host"
            self.stateChanged.emit()
            return
        if not secret:
            self._error = "Missing Secret"
            self.stateChanged.emit()
            return
        if self._loading:
            return

        self._loading = True
        self._error = ""
        self._generation += 1
        generation = self._generation
        self.stateChanged.emit()

        host = self._host
        timeout = self._timeout
        run_in_worker(
            lambda: _fetch_nightscout(host, secret, timeout),
            lambda result, error: self._on_done(generation, result, error),
            "Connection error",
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
            self._error = ""
            self._has_data = True
            self._raw_sgv = float(res["sgv"])
            self._raw_delta = float(res["delta"])
            self._direction = str(res["direction"])
            self._date_string = str(res["dateString"])
            try:
                reading_time = datetime.fromisoformat(self._date_string)
                if reading_time.tzinfo is None:
                    reading_time = reading_time.replace(tzinfo=UTC)
                self._delta_minutes = max(0, int((datetime.now(UTC) - reading_time).total_seconds() // 60))
            except ValueError, OverflowError:
                self._delta_minutes = 0
            self._recompute_display()
            self.stateChanged.emit()
