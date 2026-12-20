# pyright: reportPrivateUsage=false

import time

import pytest
from PyQt6.QtGui import QColor, QGuiApplication, QImage

from core.utils.icons import service
from core.utils.icons.service import IconService, _Icon, _Key
from core.utils.icons.sources import WindowIcon

WINDOW = WindowIcon(77)


class FakeWindow:
    def __init__(self) -> None:
        self.color = QColor("white")

    def load(self, key: _Key) -> _Icon:
        image = QImage(key.physical, key.physical, QImage.Format.Format_RGBA8888)
        image.fill(self.color)
        return _Icon(image, *service._owner_and_title(key.source), True)


def _shows(icons: IconService, expected: str) -> bool:
    deadline = time.monotonic() + 3
    while time.monotonic() < deadline:
        QGuiApplication.processEvents()
        pixmap = icons.get_icon(WINDOW, 16, 1.0)
        if pixmap is not None and pixmap.toImage().pixelColor(8, 8) == QColor(expected):
            return True
        time.sleep(0.01)
    return False


def test_icons_are_loaded_again_when_windows_switches_mode(qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch):
    window = FakeWindow()
    monkeypatch.setattr(service, "_load", window.load)
    icons = IconService()
    assert _shows(icons, "white")
    window.color = QColor("black")
    icons._theme._set_dark(not icons._theme.dark)
    assert _shows(icons, "black")
    icons._stop()
