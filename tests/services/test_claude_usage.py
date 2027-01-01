# pyright: reportPrivateUsage=false

import json
import threading
from collections.abc import Callable, Iterator
from datetime import datetime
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
from core.services.claude_usage.service import ClaudeUsageMonitor, _fetch_status_json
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
    / "ClaudeUsage"
    / "ClaudeUsage.qml"
)


def _until(condition: Callable[[], bool]) -> None:
    for _ in range(200):
        if condition():
            return
        wait(10)
    assert condition()


@cache
def _register_claude_qml() -> None:
    register_qml_types()


class _StatusHandler(BaseHTTPRequestHandler):
    indicator = "minor"
    description = "Partial outage"

    def do_GET(self) -> None:
        payload = json.dumps({"status": {"indicator": self.indicator, "description": self.description}}).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def log_message(self, format: str, *args: object) -> None:
        pass


@pytest.fixture
def status_url() -> Iterator[str]:
    server = ThreadingHTTPServer(("127.0.0.1", 0), _StatusHandler)
    threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    yield f"http://127.0.0.1:{server.server_address[1]}/api/v2/status.json"
    server.shutdown()
    server.server_close()


def _write_transcript(path: Path, ts: str, input_tok: int, output_tok: int, model: str = "claude-sonnet-4-6") -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    record: dict[str, Any] = {
        "timestamp": ts,
        "sessionId": "sess-1",
        "message": {
            "model": model,
            "usage": {
                "input_tokens": input_tok,
                "output_tokens": output_tok,
                "cache_creation_input_tokens": 0,
                "cache_read_input_tokens": 50,
            },
        },
    }
    with path.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(record) + "\n")


def test_claude_usage_scans_jsonl_and_caches_by_mtime(qapp: QGuiApplication, tmp_path: Path) -> None:
    now_iso = datetime.now().astimezone().isoformat()
    transcript = tmp_path / "projects" / "proj-a" / "session.jsonl"
    _write_transcript(transcript, now_iso, 100, 200)

    monitor = ClaudeUsageMonitor()
    monitor.setProperty("active", False)
    monitor.setProperty("configDir", str(tmp_path))
    monitor.refresh()
    _until(lambda: not monitor.loading and monitor.scanCount == 1)

    assert monitor.todayTokens == 350
    assert monitor.sessionTokens == 350
    assert monitor.reparseCount == 1

    # Idle poll with unchanged mtime/size must do zero reparsing
    monitor.refresh()
    _until(lambda: not monitor.loading and monitor.scanCount == 2)
    assert monitor.todayTokens == 350
    assert monitor.reparseCount == 1

    # Appending new usage triggers reparse of changed file
    _write_transcript(transcript, now_iso, 25, 25)
    monitor.refresh()
    _until(lambda: not monitor.loading and monitor.scanCount == 3)
    assert monitor.todayTokens == 450
    assert monitor.reparseCount == 2
    sip.delete(monitor)


def test_claude_status_polling_and_qml_widget(
    qapp: QGuiApplication, tmp_path: Path, status_url: str, monkeypatch: pytest.MonkeyPatch
) -> None:
    now_iso = datetime.now().astimezone().isoformat()
    _write_transcript(tmp_path / "projects" / "p" / "s.jsonl", now_iso, 400, 600)
    monkeypatch.setenv("CLAUDE_CONFIG_DIR", str(tmp_path))

    _register_claude_qml()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(QML_FILE)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    service = widget.findChild(ClaudeUsageMonitor)
    assert service is not None
    service.setProperty("statusUrl", status_url)
    service.setProperty("pollStatus", True)
    service.refresh()

    _until(lambda: service.todayTokens == 1050 and service.statusIndicator == "minor")
    label = find_item(widget, "label")
    assert label is not None
    assert "1.0K" in label.property("text") or "1.1K" in label.property("text")
    assert not warnings
    sip.delete(widget)


def test_claude_incremental_offset_truncation_and_url_guard(qapp: QGuiApplication, tmp_path: Path) -> None:
    now_iso = datetime.now().astimezone().isoformat()
    transcript = tmp_path / "projects" / "proj-a" / "session.jsonl"
    _write_transcript(transcript, now_iso, 100, 200)

    monitor = ClaudeUsageMonitor()
    monitor.setProperty("active", False)
    monitor.setProperty("configDir", str(tmp_path))

    first = monitor.scan_sync()
    assert first["reparsed"] == 1
    assert first["summary"]["totals"]["today"] == 350

    # Append invalid token field and incomplete trailing line, then complete it
    with transcript.open("a", encoding="utf-8") as handle:
        handle.write(
            json.dumps(
                {
                    "timestamp": now_iso,
                    "sessionId": "sess-1",
                    "message": {"model": "claude-sonnet-4-6", "usage": {"input_tokens": "bad"}},
                }
            )
            + "\n"
        )
        handle.write('{"timestamp": "' + now_iso + '", "message": {"usage": {"input_tokens": 10')

    second = monitor.scan_sync()
    assert second["reparsed"] == 1
    assert second["summary"]["totals"]["today"] == 350

    # Truncate/rewrite file with smaller payload -> offset resets cleanly
    transcript.unlink()
    _write_transcript(transcript, now_iso, 40, 10)
    third = monitor.scan_sync()
    assert third["reparsed"] == 1
    assert third["summary"]["totals"]["today"] == 100

    with pytest.raises(RuntimeError, match="Invalid status URL"):
        _fetch_status_json("file:///C:/Windows/System32/drivers/etc/hosts")
    sip.delete(monitor)
