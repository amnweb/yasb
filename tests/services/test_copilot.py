# pyright: reportPrivateUsage=false

import json
import threading
from collections.abc import Callable, Iterator
from datetime import UTC, datetime
from functools import cache
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.copilot.service import CopilotUsageMonitor, _default_fetcher, _ssl_context
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

QML_FILE = Path(__file__).resolve().parents[2] / "src" / "core" / "qml" / "Yasb" / "Widgets" / "Copilot" / "Copilot.qml"


def _until(condition: Callable[[], bool]) -> None:
    for _ in range(200):
        if condition():
            return
        wait(10)
    assert condition()


@cache
def _register_copilot_qml() -> None:
    register_qml_types()


class _CopilotHandler(BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        now = datetime.now(UTC)
        if self.path == "/user":
            payload = {"login": "octocat"}
        elif self.path.startswith("/users/octocat/settings/billing/ai_credit/usage"):
            payload = {
                "timePeriod": {"year": now.year, "month": now.month},
                "usageItems": [
                    {"product": "Copilot", "model": "Claude Sonnet 4", "grossQuantity": 250.0, "grossAmount": 10.0},
                    {"product": "Copilot", "model": "GPT-5", "grossQuantity": 50.0, "grossAmount": 2.0},
                    {"product": "Actions", "model": "runner", "grossQuantity": 999.0, "grossAmount": 99.0},
                ],
            }
        else:
            self.send_response(404)
            self.end_headers()
            return
        body = json.dumps(payload).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: object) -> None:
        pass


@pytest.fixture
def copilot_api_url() -> Iterator[str]:
    server = ThreadingHTTPServer(("127.0.0.1", 0), _CopilotHandler)
    threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    yield f"http://127.0.0.1:{server.server_address[1]}"
    server.shutdown()
    server.server_close()


def test_copilot_ssl_context_cached_per_thread() -> None:
    assert _ssl_context() is _ssl_context()


def test_copilot_usage_mockable_fetcher_and_local_http(qapp: QGuiApplication, copilot_api_url: str) -> None:
    calls: list[str] = []

    def fake_fetcher(url: str, token: str, timeout: int) -> tuple[dict[str, Any] | None, int, str | None]:
        calls.append(url)
        if url.endswith("/user"):
            return {"login": "mona"}, 200, None
        return (
            {
                "timePeriod": {"year": 2027, "month": 1},
                "usageItems": [
                    {"product": "GitHub Copilot", "model": "GPT-5", "grossQuantity": 300.0, "grossAmount": 12.0}
                ],
            },
            200,
            None,
        )

    monitor = CopilotUsageMonitor(fetcher=fake_fetcher)
    monitor.setProperty("active", False)
    monitor.setProperty("token", "test-token")
    monitor.setProperty("plan", "pro")
    monitor.setProperty("includeChart", False)
    monitor.refresh()
    _until(lambda: not monitor.loading and monitor.username == "mona")

    assert monitor.allowance == 1500
    assert monitor.totalCredits == 300.0
    assert monitor.totalCost == 12.0
    assert monitor.percentUsed == pytest.approx(20.0)
    assert monitor.creditsByModel == [{"model": "GPT-5", "credits": 300.0}]
    assert len(calls) == 2
    sip.delete(monitor)

    # Now test real HTTP parsing against local ThreadingHTTPServer
    http_monitor = CopilotUsageMonitor()
    http_monitor.setProperty("active", False)
    http_monitor.setProperty("apiBaseUrl", copilot_api_url)
    http_monitor.setProperty("token", "test-token")
    http_monitor.setProperty("plan", "pro_plus")
    http_monitor.setProperty("includeChart", False)
    http_monitor.refresh()
    _until(lambda: not http_monitor.loading and http_monitor.username == "octocat")

    assert http_monitor.allowance == 7000
    assert http_monitor.totalCredits == 300.0
    assert http_monitor.totalCost == 12.0
    assert http_monitor.creditsByModel[0] == {"model": "Claude Sonnet 4", "credits": 250.0}
    sip.delete(http_monitor)


def test_copilot_qml_loads_and_formats_label(
    qapp: QGuiApplication, copilot_api_url: str, monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setenv("YASB_COPILOT_TOKEN", "env-token")
    _register_copilot_qml()

    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(QML_FILE)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    settings = widget.property("settings")
    settings.setProperty("token", "env")
    settings.setProperty("label", "{used}/{allowance}")

    service = widget.findChild(CopilotUsageMonitor)
    assert service is not None
    service.setProperty("apiBaseUrl", copilot_api_url)
    service.setProperty("includeChart", False)
    service.refresh()

    _until(lambda: service.username == "octocat" and service.totalCredits == 300.0)
    label = find_item(widget, "label")
    assert label is not None
    assert label.property("text") == "300/1500"
    assert not warnings
    sip.delete(widget)


def test_copilot_url_guard_daily_cache_and_idle_timer(qapp: QGuiApplication) -> None:
    assert _default_fetcher("file:///etc/passwd", "tok", 5) == (None, 0, "Invalid API URL")
    assert _default_fetcher("http://example.com/user", "tok", 5) == (None, 0, "Invalid API URL")

    # Unconfigured monitor stops timer instead of polling idly
    idle_monitor = CopilotUsageMonitor()
    wait(20)
    assert not idle_monitor._timer.isActive()
    assert idle_monitor.error == "Token not configured"
    sip.delete(idle_monitor)

    # Transient day failure must not poison daily_cache with 0.0
    fail_day_1 = True

    def flaky_fetcher(url: str, token: str, timeout: int) -> tuple[dict[str, Any] | None, int, str | None]:
        if url.endswith("/user"):
            return {"login": "mona"}, 200, None
        if "&day=1" in url:
            if fail_day_1:
                return None, 500, None
            return (
                {"usageItems": [{"product": "Copilot", "model": "GPT-5", "grossQuantity": 42.0, "grossAmount": 1.0}]},
                200,
                None,
            )
        if "&day=" in url:
            return {"usageItems": []}, 200, None
        return (
            {
                "timePeriod": {"year": 2027, "month": 1},
                "usageItems": [{"product": "Copilot", "model": "GPT-5", "grossQuantity": 42.0, "grossAmount": 1.0}],
            },
            200,
            None,
        )

    monitor = CopilotUsageMonitor(fetcher=flaky_fetcher)
    monitor.setProperty("active", False)
    monitor.setProperty("token", "tok")
    monitor.setProperty("includeChart", True)
    monitor.refresh()
    _until(lambda: not monitor.loading and monitor.username == "mona")
    assert "2027-01-01" not in monitor._daily_cache

    fail_day_1 = False
    monitor.refresh()
    _until(lambda: not monitor.loading and monitor._daily_cache.get("2027-01-01") == 42.0)
    sip.delete(monitor)
