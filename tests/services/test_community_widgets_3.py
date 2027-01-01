# pyright: reportPrivateUsage=false

from pathlib import Path
from unittest.mock import MagicMock, patch

import pytest
from PyQt6.QtCore import QUrl
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlError
from PyQt6.QtQuick import QQuickItem

from core.qml_types import register_qml_types
from core.services.community import desktop_extras
from core.services.community.desktop_extras import AppMenuService, parse_leopard_state
from core.services.community.system_utils import ColorPickerService, format_color_values, parse_mbn_output
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar


def _load_widget(name: str, engine: QQmlEngine) -> tuple[QQuickItem, list[str]]:
    register_qml_types()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []

    def collect(errors: list[QQmlError]) -> None:
        warnings.extend(error.toString() for error in errors)

    engine.warnings.connect(collect)
    path: Path = BUILTIN_WIDGETS_DIR / name / f"{name}.qml"
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(path)))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [e.toString() for e in component.errors()]
    return widget, warnings


@pytest.mark.parametrize("widget_name", ["ColorPicker", "MobileData", "AppMenu", "LeopardWm", "WallpaperEngine"])
def test_batch3_widget_loads(widget_name: str, qml_engine: QQmlEngine) -> None:
    widget, warnings = _load_widget(widget_name, qml_engine)
    try:
        assert widget is not None
        assert not [w for w in warnings if "TypeError" in w or "ReferenceError" in w]
    finally:
        widget.deleteLater()


def test_format_color_values() -> None:
    upper = format_color_values(255, 128, 0, uppercase_hex=True)
    assert upper["hex"] == "#FF8000"
    assert upper["rgb"] == "rgb(255, 128, 0)"
    assert upper["hsl"] == "hsl(30, 100%, 50%)"

    lower = format_color_values(0xAB, 0xCD, 0xEF, uppercase_hex=False)
    assert lower["hex"] == "#abcdef"

    clamped = format_color_values(-10, 300, 16, uppercase_hex=True)
    assert clamped["hex"] == "#00FF10"
    assert clamped["rgb"] == "rgb(0, 255, 16)"


def test_color_picker_service_set_color_rgb(qapp: object) -> None:
    _ = qapp
    service = ColorPickerService()
    service.autoCopy = False
    service.uppercaseHex = True

    fake_cb = MagicMock()
    with patch("core.services.community.system_utils.QGuiApplication.clipboard", return_value=fake_cb):
        out_hex = service.setColorRgb(18, 52, 86, "hex")
        assert out_hex == "#123456"
        assert service.lastHex == "#123456"
        assert service.lastRgb == "rgb(18, 52, 86)"
        assert service.lastHsl.startswith("hsl(")
        fake_cb.setText.assert_not_called()

        service.autoCopy = True
        out_rgb = service.setColorRgb(10, 20, 30, "rgb")
        assert out_rgb == "rgb(10, 20, 30)"
        fake_cb.setText.assert_called_once_with("rgb(10, 20, 30)")

        service.uppercaseHex = False
        out_lower = service.setColorRgb(0xAA, 0xBB, 0xCC, "hex")
        assert out_lower == "#aabbcc"


def test_parse_mbn_output_no_modem() -> None:
    result = parse_mbn_output("There are no interfaces on the system.")
    assert result == {
        "modemPresent": False,
        "connected": False,
        "carrier": "",
        "networkType": "",
        "signal": 0,
    }


def test_parse_mbn_output_connected() -> None:
    sample = """
There is 1 interface on the system:

    Name                   : Cellular
    Interface name         : Cellular
    State                  : Connected
    Provider Name          : Acme Telecom
    Data class             : LTE
    Signal                 : 82%
"""
    result = parse_mbn_output(sample)
    assert result["modemPresent"] is True
    assert result["connected"] is True
    assert result["carrier"] == "Acme Telecom"
    assert result["networkType"] == "LTE"
    assert result["signal"] == 82


def test_parse_leopard_state() -> None:
    raw = """
{
  "layout": "bsp",
  "workspaces": [
    {"index": 1, "name": "Code", "focused": false, "windows": 2},
    {"index": 2, "name": "Web", "focused": true, "windows": 1},
    {"index": 3, "name": "Chat", "focused": false, "windows": 0}
  ]
}
"""
    parsed = parse_leopard_state(raw)
    assert parsed["connected"] is True
    assert parsed["activeLayout"] == "bsp"
    assert parsed["focusedIndex"] == 1
    assert len(parsed["workspaces"]) == 3
    assert parsed["workspaces"][0]["occupied"] is True
    assert parsed["workspaces"][2]["occupied"] is False


def test_parse_leopard_state_non_dict() -> None:
    parsed = parse_leopard_state("[]")
    assert parsed == {"connected": False, "workspaces": [], "activeLayout": "", "focusedIndex": 0}


def test_app_menu_service_exclusions(qapp: object) -> None:
    _ = qapp
    service = AppMenuService()
    service.active = False
    service.excludedProcesses = ["  Code.exe ", "DISCord.EXE"]
    assert service.excludedProcesses == ["code.exe", "discord.exe"]

    with (
        patch.object(desktop_extras, "GetForegroundWindow", return_value=12345),
        patch.object(desktop_extras, "GetWindowText", return_value=""),
        patch.object(desktop_extras, "_window_process_name", return_value="Code.exe"),
        patch.object(desktop_extras, "_read_win32_menubar") as mock_read,
    ):
        service.refresh()
        assert service.appName == ""
        assert service.items == []
        mock_read.assert_not_called()

    with (
        patch.object(desktop_extras, "GetForegroundWindow", return_value=67890),
        patch.object(desktop_extras, "GetWindowText", return_value=""),
        patch.object(desktop_extras, "_window_process_name", return_value="notepad.exe"),
        patch.object(desktop_extras, "_read_win32_menubar", return_value=[{"title": "File", "children": []}]),
    ):
        service.refresh()
        assert service.appName == "notepad"
        assert len(service.items) == 1
