# pyright: reportPrivateUsage=false

from pathlib import Path
from unittest.mock import Mock

import pytest
from PyQt6.QtGui import QColor, QGuiApplication, QImage

from core.services.wallpapers.engine import _ImageLoader, _OwnWallpapersLoader


@pytest.mark.parametrize("fit_mode", ["fill", "fit", "stretch", "center"])
def test_shared_wallpaper_is_decoded_once_without_changing_monitor_images(
    qapp: QGuiApplication, tmp_path: Path, monkeypatch: pytest.MonkeyPatch, fit_mode: str
) -> None:
    paths = [str(tmp_path / f"{index}.png") for index in range(3)]
    for index, path in enumerate(paths):
        image = QImage(91 + index, 68, QImage.Format.Format_RGB32)
        image.fill(QColor.fromRgb(50 * index, 90, 160))
        image.setPixelColor(0, 0, QColor("yellow"))
        assert image.save(path)

    # Same wallpaper on the first and third monitors, with different physical sizes.
    areas = [(0, 0, 80, 60, 1.0), (80, 0, 120, 80, 1.0), (200, 0, 60, 40, 1.5)]
    old_paths = [paths[0], paths[1], paths[0]]
    background = QColor("black")
    expected_old = [
        _ImageLoader("", path, [area], fit_mode, background)._compose(_ImageLoader._read(path))[0]
        for path, area in zip(old_paths, areas)
    ]
    expected_new = _ImageLoader(paths[2], "", areas, fit_mode, background)._compose(_ImageLoader._read(paths[2]))
    read = Mock(wraps=_ImageLoader._read)
    monkeypatch.setattr(_OwnWallpapersLoader, "_read", staticmethod(read))

    loader = _OwnWallpapersLoader(paths[2], old_paths, areas, fit_mode, background)
    loaded = Mock()
    loader.loaded.connect(loaded)
    loader.run()

    loaded.assert_called_once_with(expected_old, expected_new)
    assert [call.args[0] for call in read.call_args_list] == [paths[2], paths[0], paths[1]]


@pytest.mark.parametrize("missing", ["new", "old"])
def test_missing_wallpaper_still_abandons_the_transition(qapp: QGuiApplication, tmp_path: Path, missing: str) -> None:
    path = str(tmp_path / "present.png")
    absent = str(tmp_path / "missing.png")
    image = QImage(30, 30, QImage.Format.Format_RGB32)
    image.fill(QColor("red"))
    assert image.save(path)
    new_path = absent if missing == "new" else path
    old_paths = [path, absent if missing == "old" else path]
    loader = _OwnWallpapersLoader(new_path, old_paths, [(0, 0, 30, 30, 1.0), (30, 0, 30, 30, 1.0)], "fill", QColor())
    loaded = Mock()
    loader.loaded.connect(loaded)
    loader.run()
    loaded.assert_called_once_with([], [])
