# pyright: reportPrivateUsage=false

import json
import threading
import time
from collections.abc import Callable, Iterator
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QCoreApplication, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.libre_monitor.service import LibreHardwareMonitor, build_sensor_url
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait


class _SensorState:
    def __init__(self) -> None:
        self.requests: list[str] = []
        self.payload: dict[str, Any] = {"result": "ok", "value": 42.5, "format": "42.5 °C"}
        self.status_code = 200
        self.delay = 0.0


def _serve(state: _SensorState) -> Iterator[int]:
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            state.requests.append(self.path)
            if state.delay > 0:
                time.sleep(state.delay)
            body = json.dumps(state.payload).encode("utf-8")
            self.send_response(state.status_code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: object) -> None:
            pass

    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    yield server.server_address[1]
    server.shutdown()
    server.server_close()


def _until(condition: Callable[[], bool], timeout: int = 2000) -> bool:
    for _ in range(timeout // 10):
        QCoreApplication.processEvents()
        if condition():
            return True
        wait(10)
    return condition()


@pytest.fixture
def sensor_server(qapp: QGuiApplication) -> Iterator[tuple[int, _SensorState]]:
    state = _SensorState()
    for port in _serve(state):
        yield port, state


def test_build_sensor_url_encodes_sensor_id():
    assert build_sensor_url("http://localhost:8085", "/amdcpu/0/temperature/2") == (
        "http://localhost:8085/Sensor?action=Get&id=%2Famdcpu%2F0%2Ftemperature%2F2"
    )
    assert build_sensor_url("http://localhost:8085/Sensor", "/cpu/0") == (
        "http://localhost:8085/Sensor?action=Get&id=%2Fcpu%2F0"
    )
    assert build_sensor_url("http://localhost:8085/custom.json", "") == "http://localhost:8085/custom.json"


def test_libre_monitor_polls_json_asynchronously_and_tracks_min_max(sensor_server: tuple[int, _SensorState]):
    port, state = sensor_server
    monitor = LibreHardwareMonitor()
    monitor.setProperty("updateInterval", 500)
    monitor.setProperty("sensorId", "/amdcpu/0/load/0")
    monitor.setProperty("url", f"http://127.0.0.1:{port}")

    assert _until(lambda: monitor.property("connected") is True)
    assert monitor.property("value") == pytest.approx(42.5)
    assert monitor.property("unit") == "°C"
    assert monitor.property("minValue") == pytest.approx(42.5)
    assert monitor.property("maxValue") == pytest.approx(42.5)
    assert monitor.property("status") == "Connected"
    assert state.requests[-1] == "/Sensor?action=Get&id=%2Famdcpu%2F0%2Fload%2F0"

    state.payload = {"result": "ok", "value": 61.0, "format": "61.0 °C"}
    monitor.refresh()
    assert _until(lambda: monitor.property("value") == pytest.approx(61.0))
    assert monitor.property("minValue") == pytest.approx(42.5)
    assert monitor.property("maxValue") == pytest.approx(61.0)
    assert len(monitor.property("history")) == 2
    sip.delete(monitor)


def test_libre_monitor_is_interval_gated_and_non_blocking(sensor_server: tuple[int, _SensorState]):
    port, state = sensor_server
    state.delay = 0.15
    monitor = LibreHardwareMonitor()
    monitor.setProperty("updateInterval", 5000)
    monitor.setProperty("sensorId", "/cpu/0")
    monitor.setProperty("url", f"http://127.0.0.1:{port}")

    # Wait until the first request begins on the background thread; GUI thread must stay responsive
    assert _until(lambda: len(state.requests) == 1)
    start = time.monotonic()
    QCoreApplication.processEvents()
    assert time.monotonic() - start < 0.08

    # Wait for first response
    assert _until(lambda: monitor.property("connected") is True)
    # Repeated interval-gated poll() calls within updateInterval must not fire additional HTTP requests
    monitor.poll()
    monitor.poll()
    wait(30)
    assert len(state.requests) == 1
    sip.delete(monitor)


def test_libre_monitor_handles_sensor_auth_and_connection_errors(sensor_server: tuple[int, _SensorState]):
    port, state = sensor_server
    state.payload = {"result": "fail"}
    monitor = LibreHardwareMonitor()
    monitor.setProperty("updateInterval", 5000)
    monitor.setProperty("sensorId", "/missing")
    monitor.setProperty("url", f"http://127.0.0.1:{port}")

    assert _until(lambda: monitor.property("error") != "")
    assert monitor.property("connected") is False

    state.status_code = 401
    monitor.refresh()
    assert _until(lambda: "auth" in monitor.property("status").lower())
    assert monitor.property("connected") is False
    sip.delete(monitor)


def test_libre_monitor_qml_widget_renders_sensor_value(sensor_server: tuple[int, _SensorState]):
    port, state = sensor_server
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(
        engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "LibreMonitor" / "LibreMonitor.qml"))
    )
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    settings = widget.property("settings")
    settings.setProperty("url", f"http://127.0.0.1:{port}")
    settings.setProperty("sensorId", "/amdcpu/0/temperature/2")
    settings.setProperty("updateInterval", 500)
    settings.setProperty("label", "{value}{unit}")

    label = find_item(widget, "label")
    assert label is not None
    assert _until(lambda: "42.5" in label.property("text"))
    assert "°C" in label.property("text")
    widget.togglePopup()
    wait(20)
    assert not warnings
    sip.delete(widget)


def test_libre_monitor_rejects_non_http_urls_and_invalid_values(qapp: QGuiApplication):
    from core.services.libre_monitor.service import _parse_payload, fetch_sensor

    assert build_sensor_url("file:///C:/Windows/win.ini", "/cpu/0") == ""
    assert build_sensor_url("ftp://localhost:8085", "/cpu/0") == ""

    outcome = fetch_sensor("file:///C:/Windows/win.ini", 1.0, "", "", 1)
    assert outcome.ok is False
    assert outcome.status == "Invalid URL"

    assert _parse_payload({"result": "ok", "value": True}, 1).ok is False
    assert _parse_payload({"result": "ok", "value": float("nan")}, 1).ok is False

    monitor = LibreHardwareMonitor()
    monitor.setProperty("url", "ftp://invalid.local")
    assert _until(lambda: monitor.property("status") == "Invalid URL")
    assert monitor.property("connected") is False
    sip.delete(monitor)


def test_libre_monitor_reuses_http_keep_alive_connection(qapp: QGuiApplication):
    connections = 0
    requests = 0

    class KeepAliveHandler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def setup(self) -> None:
            nonlocal connections
            connections += 1
            super().setup()

        def do_GET(self) -> None:
            nonlocal requests
            requests += 1
            body = json.dumps({"result": "ok", "value": 50.0 + requests, "format": "50.0 °C"}).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: object) -> None:
            pass

    server = ThreadingHTTPServer(("127.0.0.1", 0), KeepAliveHandler)
    threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    try:
        port = server.server_address[1]
        monitor = LibreHardwareMonitor()
        monitor.setProperty("updateInterval", 5000)
        monitor.setProperty("sensorId", "/cpu/0")
        monitor.setProperty("url", f"http://127.0.0.1:{port}")
        assert _until(lambda: requests == 1 and monitor.property("connected") is True)
        monitor.refresh()
        assert _until(lambda: requests == 2 and monitor.property("value") == pytest.approx(52.0))
        assert connections == 1
        sip.delete(monitor)
    finally:
        server.shutdown()
        server.server_close()
