import json
from collections.abc import Callable, Iterator
from typing import Any

import pytest
from PyQt6 import sip
from PyQt6.QtCore import Q_ARG, QMetaObject, QObject, QUrl
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtNetwork import QHostAddress
from PyQt6.QtQml import QQmlComponent, QQmlEngine
from PyQt6.QtQuick import QQuickItem
from PyQt6.QtWebSockets import QWebSocket, QWebSocketServer

from core.qml_types import register_qml_types
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait


def until(condition: Callable[[], Any], timeout_ms: int = 3000) -> None:
    for _ in range(timeout_ms // 10):
        if condition():
            return
        wait(10)
    assert condition()


class FakeGlazewm(QObject):
    def __init__(self) -> None:
        super().__init__()
        self.server = QWebSocketServer("glazewm", QWebSocketServer.SslMode.NonSecureMode, self)
        assert self.server.listen(QHostAddress(QHostAddress.SpecialAddress.LocalHost), 0)
        self.uri = f"ws://127.0.0.1:{self.server.serverPort()}"
        self.server.newConnection.connect(self._accept)
        self.clients: list[QWebSocket] = []
        self.commands: list[str] = []
        self.answers: dict[str, Any] = {}

    def _accept(self) -> None:
        client = self.server.nextPendingConnection()
        assert client is not None
        self.clients.append(client)
        client.textMessageReceived.connect(lambda text: self._message(client, text))

    def _message(self, client: QWebSocket, text: str) -> None:
        if text.startswith("command "):
            self.commands.append(text.removeprefix("command "))
            data: Any = {"subjectContainerId": "container"}
        elif text.startswith("sub "):
            data = {"subscriptionId": "subscription"}
        else:
            data = self.answers.get(text, {})
        client.sendTextMessage(
            json.dumps({"messageType": "client_response", "clientMessage": text, "data": data, "success": True})
        )

    def send_event(self, kind: str, data: dict[str, Any] | None = None) -> None:
        for client in self.clients:
            client.sendTextMessage(
                json.dumps({"messageType": "event_subscription", "data": {"eventType": kind, **(data or {})}})
            )

    def stop(self) -> None:
        for client in self.clients:
            client.close()
        self.server.close()


@pytest.fixture
def glazewm(qapp: QGuiApplication) -> Iterator[FakeGlazewm]:
    server = FakeGlazewm()
    yield server
    server.stop()


def load_widget(folder: str, qml_file: str, uri: str) -> tuple[QQuickItem, QQmlEngine, list[str]]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []
    engine.warnings.connect(lambda errors: warnings.extend(e.toString() for e in errors))
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / folder / qml_file)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    widget.property("settings").setProperty("serverUri", uri)
    return widget, engine, warnings


def test_glazewm_binding_mode_widget(glazewm: FakeGlazewm):
    glazewm.answers["query binding-modes"] = {"bindingModes": []}
    widget, _engine, warnings = load_widget("GlazewmBindingMode", "GlazewmBindingMode.qml", glazewm.uri)
    try:
        until(lambda: widget.property("connected"))
        assert not widget.property("shown")

        glazewm.answers["query binding-modes"] = {"bindingModes": [{"name": "resize", "displayName": "Resize"}]}
        glazewm.send_event("binding_modes_changed")
        until(lambda: widget.property("shown"))
        label = find_item(widget, "label")
        assert label is not None and label.property("text") == "Resize"

        QMetaObject.invokeMethod(widget, "disableBindingMode")
        until(lambda: glazewm.commands == ["wm-disable-binding-mode --name resize"])

        settings = widget.property("settings")
        settings.setProperty("bindingModesToCycleThrough", ["resize", "pause"])
        QMetaObject.invokeMethod(widget, "cycleBindingMode", Q_ARG(int, 1))
        until(lambda: glazewm.commands[-1] == "wm-enable-binding-mode --name pause")
    finally:
        sip.delete(widget)
    assert not warnings


def test_glazewm_tiling_direction_widget(glazewm: FakeGlazewm):
    glazewm.answers["query tiling-direction"] = {"tilingDirection": "horizontal"}
    widget, _engine, warnings = load_widget("GlazewmTilingDirection", "GlazewmTilingDirection.qml", glazewm.uri)
    try:
        settings = widget.property("settings")
        settings.setProperty("horizontalIcon", "H-ICON")
        settings.setProperty("verticalIcon", "V-ICON")
        settings.setProperty("horizontalLabel", "Horiz")
        settings.setProperty("verticalLabel", "Vert")

        until(lambda: widget.property("connected") and widget.property("direction") == "horizontal")
        icon = find_item(widget, "icon")
        label = find_item(widget, "label")
        assert icon is not None and icon.property("text") == "H-ICON"
        assert label is not None and label.property("text") == "Horiz"

        glazewm.answers["query tiling-direction"] = {"tilingDirection": "vertical"}
        glazewm.send_event("tiling_direction_changed")
        until(lambda: widget.property("direction") == "vertical")
        assert icon.property("text") == "V-ICON"
        assert label.property("text") == "Vert"

        QMetaObject.invokeMethod(widget, "toggleDirection")
        until(lambda: glazewm.commands == ["toggle-tiling-direction"])
    finally:
        sip.delete(widget)
    assert not warnings


def test_glazewm_binding_mode_null_icons_and_offline_tooltip(glazewm: FakeGlazewm):
    glazewm.answers["query binding-modes"] = {"bindingModes": []}
    widget, _engine, warnings = load_widget("GlazewmBindingMode", "GlazewmBindingMode.qml", glazewm.uri)
    try:
        settings = widget.property("settings")
        settings.setProperty("icons", None)
        settings.setProperty("defaultIcon", "DEF")
        settings.setProperty("hideIfOffline", False)
        settings.setProperty("offlineLabel", "OFF")
        assert widget.property("currentIcon") == "DEF"
        tooltip = widget.findChild(object, "tooltip")
        assert tooltip is not None
        assert tooltip.property("text") == "GlazeWM Offline"
    finally:
        sip.delete(widget)
    assert not warnings
