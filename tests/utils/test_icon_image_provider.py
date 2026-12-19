from types import SimpleNamespace

import pytest
from PyQt6.QtCore import QSize
from PyQt6.QtGui import QColor, QGuiApplication, QImage, QPixmap

from core.utils.icons.image_provider import IconImageProvider
from core.utils.icons.service import IconService
from core.utils.icons.sources import IconSource


@pytest.mark.parametrize(("tint", "alpha"), [("ff00ff", 255), ("80ff00ff", 128)])
def test_taskbar_icon_tint_preserves_alpha_and_the_cached_icon(
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch, tint: str, alpha: int
):
    image = QImage(3, 1, QImage.Format.Format_ARGB32)
    image.setPixelColor(0, 0, QColor(20, 40, 60))
    image.setPixelColor(1, 0, QColor(40, 60, 80, 128))
    image.setPixelColor(2, 0, QColor(0, 0, 0, 0))
    cached = QPixmap.fromImage(image)

    def get_icon(_source: IconSource, _size: int, _dpr: float) -> QPixmap:
        return cached

    monkeypatch.setattr(IconService, "instance", lambda: SimpleNamespace(get_icon=get_icon))
    provider = IconImageProvider()
    tinted, size = provider.requestPixmap(f"window/123/1/tint/{tint}", QSize(3, 1))
    output = tinted.toImage()
    assert size == image.size()
    assert [output.pixelColor(x, 0).getRgb() for x in range(3)] == [
        (255, 0, 255, alpha),
        (255, 0, 255, (128 * alpha + 127) // 255),
        (0, 0, 0, 0),
    ]

    ordinary, _ = provider.requestPixmap("window/123/1", QSize(3, 1))
    assert ordinary.toImage().pixelColor(0, 0) == QColor(20, 40, 60)
