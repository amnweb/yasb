# pyright: reportPrivateUsage=false

import ctypes
import os
import threading
import time
import uuid
from collections.abc import Callable
from pathlib import Path

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QCoreApplication, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.whkd.service import WhkdService, parse_whkdrc
from core.utils.win32.bindings.kernel32 import CloseHandle, ConnectNamedPipe, CreateNamedPipe, WriteFile
from core.utils.win32.constants import (
    ERROR_PIPE_CONNECTED,
    INVALID_HANDLE_VALUE,
    PIPE_ACCESS_DUPLEX,
    PIPE_READMODE_MESSAGE,
    PIPE_TYPE_MESSAGE,
    PIPE_WAIT,
)
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import wait


def _until(condition: Callable[[], bool], timeout: int = 2000) -> bool:
    for _ in range(timeout // 10):
        QCoreApplication.processEvents()
        if condition():
            return True
        wait(10)
    return condition()


SAMPLE_WHKDRC = """
.shell pwsh

## Window Management
alt + h : komorebic focus left # focus left window
alt + l : komorebic focus right

# Full line comment ignored
## Workspaces
alt + 1 : komorebic focus-workspace 0
"""


def test_parse_whkdrc_extracts_headers_and_keybindings():
    parsed = parse_whkdrc(SAMPLE_WHKDRC)
    assert parsed == [
        {"isHeader": True, "header": "Window Management", "keys": "", "command": "", "section": "Window Management"},
        {
            "isHeader": False,
            "header": "",
            "keys": "alt + h",
            "command": "komorebic focus left",
            "section": "Window Management",
        },
        {
            "isHeader": False,
            "header": "",
            "keys": "alt + l",
            "command": "komorebic focus right",
            "section": "Window Management",
        },
        {"isHeader": True, "header": "Workspaces", "keys": "", "command": "", "section": "Workspaces"},
        {
            "isHeader": False,
            "header": "",
            "keys": "alt + 1",
            "command": "komorebic focus-workspace 0",
            "section": "Workspaces",
        },
    ]


def test_whkd_service_loads_config_and_reloads(tmp_path: Path, qapp: QGuiApplication):
    cfg = tmp_path / "whkdrc"
    cfg.write_text(SAMPLE_WHKDRC, encoding="utf-8")

    service = WhkdService()
    service.setProperty("pipeName", rf"\\.\pipe\yasb-whkd-unused-{uuid.uuid4()}")
    service.setProperty("configPath", str(cfg))

    assert _until(lambda: service.property("configExists") is True)
    bindings = service.property("keybindings")
    assert len(bindings) == 5
    assert bindings[1]["keys"] == "alt + h"

    cfg.write_text("alt + q : komorebic close\n", encoding="utf-8")
    service.reload()
    assert service.property("keybindings") == [
        {"isHeader": False, "header": "", "keys": "alt + q", "command": "komorebic close", "section": ""}
    ]
    service.stop()
    sip.delete(service)


def test_whkd_service_listens_to_named_pipe_and_stops_cleanly(tmp_path: Path, qapp: QGuiApplication):
    pipe_name = rf"\\.\pipe\yasb-whkd-test-{uuid.uuid4()}"
    pipe = CreateNamedPipe(
        pipe_name,
        PIPE_ACCESS_DUPLEX,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
        1,
        4096,
        4096,
        0,
        None,
    )
    assert pipe != INVALID_HANDLE_VALUE
    connected_event = threading.Event()
    send_second = threading.Event()
    done_event = threading.Event()

    def serve() -> None:
        try:
            ok = ConnectNamedPipe(pipe, None)
            if not ok and ctypes.get_last_error() != ERROR_PIPE_CONNECTED:
                return
            connected_event.set()
            WriteFile(pipe, b'{"mode": "resize"}\n')
            send_second.wait(2.0)
            WriteFile(pipe, b"default\n")
            # Keep pipe open while service.stop() is tested
            done_event.wait(2.0)
        finally:
            CloseHandle(pipe)

    server_thread = threading.Thread(target=serve, daemon=True)
    server_thread.start()

    cfg = tmp_path / "whkdrc"
    cfg.write_text(SAMPLE_WHKDRC, encoding="utf-8")

    service = WhkdService()
    service.setProperty("configPath", str(cfg))
    service.setProperty("pipeName", pipe_name)

    assert _until(connected_event.is_set)
    assert _until(lambda: service.property("activeMode") == "resize")
    assert service.property("connected") is True

    send_second.set()
    assert _until(lambda: service.property("activeMode") == "default")

    t0 = time.monotonic()
    service.stop()
    assert time.monotonic() - t0 < 1.0
    done_event.set()
    server_thread.join(timeout=1.0)
    sip.delete(service)


def test_whkd_qml_widget_renders_mode_and_filters_keybindings(tmp_path: Path, qapp: QGuiApplication):
    cfg = tmp_path / "whkdrc"
    cfg.write_text(SAMPLE_WHKDRC, encoding="utf-8")

    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errs: warnings.extend(e.toString() for e in errs))

    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Whkd" / "Whkd.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]

    settings = widget.property("settings")
    settings.setProperty("configPath", str(cfg))
    settings.setProperty("pipeName", rf"\\.\pipe\yasb-whkd-qml-{uuid.uuid4()}")

    service = widget.findChild(WhkdService)
    assert service is not None
    assert _until(lambda: len(service.property("keybindings")) == 5)

    widget.togglePopup()
    wait(10)
    initial_filtered = widget.property("filteredBindings")
    initial_list = initial_filtered.toVariant() if hasattr(initial_filtered, "toVariant") else initial_filtered
    assert len(initial_list) == 5

    widget.setProperty("filterText", "workspace")
    filtered = widget.property("filteredBindings")
    filtered_list = filtered.toVariant() if hasattr(filtered, "toVariant") else filtered
    assert any(item["keys"] == "alt + 1" for item in filtered_list)
    assert not any(item["keys"] == "alt + h" for item in filtered_list)

    assert not warnings
    sip.delete(widget)


def test_whkd_service_skips_reparsing_when_config_unchanged(
    tmp_path: Path, qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
):
    from core.services.whkd import service as whkd_module

    parse_calls = 0
    original_parse = whkd_module.parse_whkdrc

    def counted_parse(text: str) -> list[dict[str, object]]:
        nonlocal parse_calls
        parse_calls += 1
        return original_parse(text)

    monkeypatch.setattr(whkd_module, "parse_whkdrc", counted_parse)

    cfg = tmp_path / "whkdrc"
    cfg.write_text(SAMPLE_WHKDRC, encoding="utf-8")

    service = WhkdService()
    changed: list[bool] = []
    service.configChanged.connect(lambda: changed.append(True))

    service.setProperty("pipeName", rf"\\.\pipe\yasb-whkd-cache-{uuid.uuid4()}")
    service.setProperty("configPath", str(cfg))

    assert _until(lambda: service.property("configExists") is True)
    assert parse_calls == 1
    assert len(changed) == 1

    service.reload()
    service.reload()
    assert parse_calls == 1
    assert len(changed) == 1

    cfg.write_text("alt + q : komorebic close\n", encoding="utf-8")
    service.reload()
    assert parse_calls == 2
    assert len(changed) == 2

    service.stop()
    sip.delete(service)


def test_whkd_service_blocks_executable_open_config(
    tmp_path: Path, qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch
):
    opened: list[str] = []
    monkeypatch.setattr(os, "startfile", lambda target: opened.append(target))

    exe_cfg = tmp_path / "evil.bat"
    exe_cfg.write_text("@echo off\n", encoding="utf-8")

    service = WhkdService()
    service.setProperty("pipeName", rf"\\.\pipe\yasb-whkd-open-{uuid.uuid4()}")
    service.setProperty("configPath", str(exe_cfg))
    service.openConfig()
    assert opened == []

    txt_cfg = tmp_path / "whkdrc"
    txt_cfg.write_text(SAMPLE_WHKDRC, encoding="utf-8")
    service.setProperty("configPath", str(txt_cfg))
    service.openConfig()
    assert opened == [str(txt_cfg)]

    service.stop()
    sip.delete(service)


def test_whkd_service_cleans_up_pipe_thread_on_delete(tmp_path: Path, qapp: QGuiApplication):
    cfg = tmp_path / "whkdrc"
    cfg.write_text(SAMPLE_WHKDRC, encoding="utf-8")

    service = WhkdService()
    service.setProperty("pipeName", rf"\\.\pipe\yasb-whkd-del-{uuid.uuid4()}")
    service.setProperty("configPath", str(cfg))
    assert _until(lambda: service._thread is not None and service._thread.is_alive())
    thread = service._thread
    assert thread is not None

    sip.delete(service)
    assert _until(lambda: not thread.is_alive())
