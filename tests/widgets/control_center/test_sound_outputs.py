from typing import cast

import pytest
from pydantic import ValidationError
from PyQt6.QtWidgets import QApplication, QPushButton, QWidget

from core.validation.widgets.yasb.control_center import ControlCenterConfig, SoundOutputsSectionConfig
from core.widgets.services.control_center.sections.sound_outputs import SoundOutputsSectionWidget
from core.widgets.services.volume.service import AudioOutputService


class FakeOutputService:
    def __init__(self) -> None:
        self.devices = [("a", "Speakers"), ("b", "Headphones"), ("c", "Monitor")]
        self.current = "a"
        self.calls: list[str] = []

    def get_all_devices(self) -> list[tuple[str, str]]:
        return self.devices

    def get_default_device_id(self) -> str:
        return self.current

    def set_default_device(self, device_id: str) -> bool:
        self.calls.append(device_id)
        self.current = device_id
        return True


def test_output_grid_refresh_and_selection(qapp: QApplication) -> None:
    service = FakeOutputService()
    parent = QWidget()
    config = SoundOutputsSectionConfig(show=True, columns=2, button_size=64, max_rows=1)
    section = SoundOutputsSectionWidget(parent, config, cast(AudioOutputService, service))
    first = cast(QPushButton, section._grid.itemAtPosition(0, 0).widget())
    second = cast(QPushButton, section._grid.itemAtPosition(0, 1).widget())
    assert first.accessibleName() == "Speakers"
    assert first.property("class") == "output-button active"
    assert second.width() == second.height() == 64
    assert section._grid.itemAtPosition(1, 0).widget().accessibleName() == "Monitor"
    second.click()
    assert service.calls == ["b"]
    assert section._grid.itemAtPosition(0, 1).widget().property("class") == "output-button active"
    service.devices = [("c", "Monitor")]
    section.refresh_state()
    assert section._grid.count() == 1
    assert section._grid.itemAtPosition(0, 0).widget().accessibleName() == "Monitor"
    service.devices = []
    section.refresh_state()
    assert section._grid.itemAtPosition(0, 0).widget().text() == "No available sound outputs"


def test_output_config_is_opt_in_and_validated() -> None:
    assert not ControlCenterConfig().sections.sound_outputs.show
    for columns in (1, 2, 3, 4):
        assert SoundOutputsSectionConfig(columns=columns).columns == columns
    for columns in (0, 5):
        with pytest.raises(ValidationError):
            SoundOutputsSectionConfig(columns=columns)


def test_device_notifications_invalidate_the_output_list() -> None:
    from unittest.mock import Mock

    from core.widgets.services.volume.service import _SharedDeviceCallback

    service = Mock()
    callback = _SharedDeviceCallback(service)
    callback.on_device_added("a")
    callback.on_device_removed("a")
    assert service.device_change_requested.emit.call_count == 2


def test_output_icon_modes_and_overrides(qapp: QApplication) -> None:
    from PyQt6.QtWidgets import QLabel

    service = FakeOutputService()
    parent = QWidget()
    config = SoundOutputsSectionConfig(label_mode="icon", icons={"headphones": "H"}, default_icon="?")
    section = SoundOutputsSectionWidget(parent, config, cast(AudioOutputService, service))
    first = cast(QPushButton, section._grid.itemAtPosition(0, 0).widget())
    second = cast(QPushButton, section._grid.itemAtPosition(0, 1).widget())
    assert first.findChild(QLabel).text() == "?"
    assert second.findChild(QLabel).text() == "H"
    assert second.accessibleName() == "Headphones"
    both = SoundOutputsSectionWidget(
        parent, SoundOutputsSectionConfig(label_mode="both"), cast(AudioOutputService, service)
    )
    button = cast(QPushButton, both._grid.itemAtPosition(0, 1).widget())
    assert [label.text() for label in button.findChildren(QLabel)] == ["🎧", "Headphones"]
