# pyright: reportPrivateUsage=false

import hashlib
import json
import threading
from collections.abc import Callable, Iterator
from datetime import UTC, datetime, timedelta
from functools import cache
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.glucose.service import GlucoseService, _fetch_nightscout, _ssl_context
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

QML_FILE = (
    Path(__file__).resolve().parents[2]
    / "src"
    / "core"
    / "qml"
    / "Yasb"
    / "Widgets"
    / "GlucoseMonitor"
    / "GlucoseMonitor.qml"
)


def _until(condition: Callable[[], bool]) -> None:
    for _ in range(200):
        if condition():
            return
        wait(10)
    assert condition()


@cache
def _register_glucose_qml() -> None:
    register_qml_types()


class _NightscoutHandler(BaseHTTPRequestHandler):
    last_path = ""
    status_code = 200
    sgv = 108

    def do_GET(self) -> None:
        _NightscoutHandler.last_path = self.path
        if self.status_code != 200:
            self.send_response(self.status_code)
            self.end_headers()
            return
        ts = (datetime.now(UTC) - timedelta(minutes=3)).strftime("%Y-%m-%dT%H:%M:%S.000%z")
        payload = json.dumps([{"sgv": self.sgv, "delta": 9.0, "dateString": ts, "direction": "FortyFiveUp"}]).encode(
            "utf-8"
        )
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def log_message(self, format: str, *args: object) -> None:
        pass


@pytest.fixture
def nightscout_host() -> Iterator[str]:
    _NightscoutHandler.status_code = 200
    _NightscoutHandler.sgv = 108
    server = ThreadingHTTPServer(("127.0.0.1", 0), _NightscoutHandler)
    threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    yield f"http://127.0.0.1:{server.server_address[1]}"
    server.shutdown()
    server.server_close()


def test_glucose_ssl_context_cached_per_thread() -> None:
    assert _ssl_context() is _ssl_context()


def test_glucose_service_fetches_nightscout_over_local_http(qapp: QGuiApplication, nightscout_host: str) -> None:
    service = GlucoseService()
    service.setProperty("active", False)
    service.setProperty("host", nightscout_host)
    service.setProperty("secret", "my-secret")
    service.setProperty("units", "mmol/l")
    service.setProperty("minRange", 4.0)
    service.setProperty("maxRange", 9.0)
    service.refresh()

    _until(lambda: not service.loading and service.hasData)
    expected_hash = hashlib.sha1(b"my-secret").hexdigest()
    assert _NightscoutHandler.last_path == f"/api/v1/entries/current.json?secret={expected_hash}"
    assert service.sgv == "6.0"
    assert service.sgvDelta == "0.5"
    assert service.direction == "FortyFiveUp"
    assert service.inRange is True
    assert service.deltaMinutes >= 2

    # Out-of-range reading in mg/dl
    _NightscoutHandler.sgv = 216
    service.setProperty("units", "mg/dl")
    service.setProperty("minRange", 70.0)
    service.setProperty("maxRange", 180.0)
    service.refresh()
    _until(lambda: not service.loading and service.sgv == "216")
    assert service.inRange is False
    sip.delete(service)


def test_glucose_qml_loads_and_renders_reading(
    qapp: QGuiApplication, nightscout_host: str, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setenv("NS_SECRET", "env-secret")
    _register_glucose_qml()

    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(QML_FILE)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    settings = widget.property("settings")
    settings.setProperty("host", nightscout_host)
    settings.setProperty("secret", "env")
    settings.setProperty("secretEnvName", "NS_SECRET")

    service = widget.findChild(GlucoseService)
    assert service is not None
    _until(lambda: service.hasData and service.sgv == "6.0")

    label = find_item(widget, "label")
    assert label is not None
    assert "6.0" in label.property("text")
    assert not warnings
    sip.delete(widget)


def test_glucose_url_guard_and_idle_timer(qapp: QGuiApplication) -> None:
    with pytest.raises(RuntimeError, match="Invalid Nightscout host URL"):
        _fetch_nightscout("file:///C:/secret", "sec", 5)

    idle_service = GlucoseService()
    wait(20)
    assert not idle_service._timer.isActive()
    assert idle_service.error == "Missing Host"
    sip.delete(idle_service)
