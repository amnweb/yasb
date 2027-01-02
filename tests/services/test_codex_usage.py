# pyright: reportPrivateUsage=false

import json
from collections.abc import Callable
from datetime import datetime
from functools import cache
from pathlib import Path
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.codex_usage.service import CodexUsageMonitor
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait

QML_FILE = (
    Path(__file__).resolve().parents[2] / "src" / "core" / "qml" / "Yasb" / "Widgets" / "CodexUsage" / "CodexUsage.qml"
)


def _until(condition: Callable[[], bool]) -> None:
    for _ in range(200):
        if condition():
            return
        wait(10)
    assert condition()


@cache
def _register_codex_qml() -> None:
    register_qml_types()


def _write_codex_session(path: Path, ts: str, total_tokens: int, model: str = "gpt-5-codex") -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    events: list[dict[str, Any]] = [
        {"type": "session_meta", "timestamp": ts, "payload": {"model": model}},
        {
            "type": "event_msg",
            "timestamp": ts,
            "payload": {
                "type": "token_count",
                "info": {
                    "total_token_usage": {
                        "input_tokens": total_tokens // 2,
                        "cached_input_tokens": 0,
                        "output_tokens": total_tokens - total_tokens // 2,
                        "reasoning_output_tokens": 0,
                        "total_tokens": total_tokens,
                    }
                },
            },
        },
    ]
    with path.open("a", encoding="utf-8") as handle:
        for ev in events:
            handle.write(json.dumps(ev) + "\n")


def test_codex_usage_scans_sessions_and_caches_by_mtime(qapp: QGuiApplication, tmp_path: Path) -> None:
    now_iso = datetime.now().astimezone().isoformat()
    session_file = tmp_path / "sessions" / "2027" / "01" / "rollout.jsonl"
    _write_codex_session(session_file, now_iso, 600)

    monitor = CodexUsageMonitor()
    monitor.setProperty("active", False)
    monitor.setProperty("codexHome", str(tmp_path))
    monitor.refresh()
    _until(lambda: not monitor.loading and monitor.scanCount == 1)

    assert monitor.todayTokens == 600
    assert monitor.weekTokens == 600
    assert monitor.reparseCount == 1
    assert monitor.models[0]["name"] == "gpt-5-codex"

    # Idle poll with unchanged file must do zero reparsing
    monitor.refresh()
    _until(lambda: not monitor.loading and monitor.scanCount == 2)
    assert monitor.todayTokens == 600
    assert monitor.reparseCount == 1

    # Cumulative total increases to 1100 -> delta is +500
    _write_codex_session(session_file, now_iso, 1100)
    monitor.refresh()
    _until(lambda: not monitor.loading and monitor.scanCount == 3)
    assert monitor.todayTokens == 1100
    assert monitor.reparseCount == 2
    sip.delete(monitor)


def test_codex_qml_widget_loads_and_displays_tokens(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    now_iso = datetime.now().astimezone().isoformat()
    _write_codex_session(tmp_path / "archived_sessions" / "old.jsonl", now_iso, 1500)
    monkeypatch.setenv("CODEX_HOME", str(tmp_path))

    _register_codex_qml()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(QML_FILE)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    service = widget.findChild(CodexUsageMonitor)
    assert service is not None
    _until(lambda: service.todayTokens == 1500)

    label = find_item(widget, "label")
    assert label is not None
    assert "1.5K" in label.property("text")
    assert not warnings
    sip.delete(widget)


def test_codex_incremental_truncation_and_malformed_counts(qapp: QGuiApplication, tmp_path: Path) -> None:
    now_iso = datetime.now().astimezone().isoformat()
    session_file = tmp_path / "sessions" / "2027" / "01" / "rollout.jsonl"
    _write_codex_session(session_file, now_iso, 600)

    monitor = CodexUsageMonitor()
    monitor.setProperty("active", False)
    monitor.setProperty("codexHome", str(tmp_path))

    first = monitor.scan_sync()
    assert first["reparsed"] == 1
    assert first["summary"]["periods"]["today"] == 600

    # Append boolean/NaN-like invalid record (ignored) then valid update
    with session_file.open("a", encoding="utf-8") as handle:
        handle.write(
            json.dumps(
                {
                    "type": "event_msg",
                    "timestamp": now_iso,
                    "payload": {"type": "token_count", "info": {"total_token_usage": {"total_tokens": True}}},
                }
            )
            + "\n"
        )
    _write_codex_session(session_file, now_iso, 900)
    second = monitor.scan_sync()
    assert second["reparsed"] == 1
    assert second["summary"]["periods"]["today"] == 900

    # Truncate/rewrite file -> cumulative delta resets cleanly
    session_file.unlink()
    _write_codex_session(session_file, now_iso, 250)
    third = monitor.scan_sync()
    assert third["reparsed"] == 1
    assert third["summary"]["periods"]["today"] == 250
    sip.delete(monitor)
