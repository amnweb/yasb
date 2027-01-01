from __future__ import annotations

from functools import partial
from typing import TYPE_CHECKING

from PyQt6.QtCore import Qt
from PyQt6.QtWidgets import QFrame, QGridLayout, QLabel, QPushButton, QScrollArea, QVBoxLayout, QWidget

from core.validation.widgets.yasb.control_center import SoundOutputsSectionConfig

if TYPE_CHECKING:
    from core.widgets.services.volume.service import AudioOutputService


class SoundOutputsSectionWidget(QFrame):
    """Selectable grid of active Windows audio output devices."""

    def __init__(self, parent: QWidget, config: SoundOutputsSectionConfig, service: AudioOutputService | None):
        super().__init__(parent)
        self.config = config
        self._service = service
        self._snapshot: tuple[tuple[tuple[str, str | None], ...], str | None] | None = None
        self.setProperty("class", "section sound-outputs")
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(6)
        if config.title:
            title = QLabel(config.title, self)
            title.setProperty("class", "title")
            layout.addWidget(title)
        self._scroll = QScrollArea(self)
        self._scroll.setProperty("class", "output-scroll")
        self._scroll.setWidgetResizable(True)
        self._scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        content = QWidget(self._scroll)
        content.setProperty("class", "output-grid")
        self._grid = QGridLayout(content)
        self._grid.setContentsMargins(0, 0, 0, 0)
        self._grid.setSpacing(6)
        self._grid.setAlignment(Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignTop)
        self._scroll.setWidget(content)
        layout.addWidget(self._scroll)
        self.refresh_state()

    def refresh_state(self) -> None:
        devices = self._service.get_all_devices() if self._service else []
        current = self._service.get_default_device_id() if self._service else None
        snapshot = (tuple(devices), current)
        if snapshot == self._snapshot:
            return
        self._snapshot = snapshot
        while self._grid.count():
            item = self._grid.takeAt(0)
            if item is None:
                break
            widget = item.widget()
            if widget is not None:
                widget.deleteLater()
        for index, (device_id, name) in enumerate(devices):
            name = name or "Audio device"
            button = QPushButton(self._scroll)
            button.setProperty("class", "output-button active" if device_id == current else "output-button")
            button.setAccessibleName(name)
            button.setToolTip(name)
            button.setFixedSize(self.config.button_size, self.config.button_size)
            button_layout = QVBoxLayout(button)
            button_layout.setContentsMargins(4, 4, 4, 4)
            if self.config.label_mode in ("icon", "both"):
                icon = next(
                    (value for key, value in self.config.icons.items() if key and key.casefold() in name.casefold()),
                    self.config.default_icon,
                )
                icon_label = QLabel(icon, button)
                icon_label.setProperty("class", "output-icon")
                icon_label.setAlignment(Qt.AlignmentFlag.AlignCenter)
                icon_label.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
                button_layout.addWidget(icon_label)
            if self.config.label_mode in ("text", "both"):
                label = QLabel(name, button)
                label.setProperty("class", "output-name")
                label.setWordWrap(True)
                label.setAlignment(Qt.AlignmentFlag.AlignCenter)
                label.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents)
                button_layout.addWidget(label)
            button.clicked.connect(partial(self._select_device, device_id))
            self._grid.addWidget(button, index // self.config.columns, index % self.config.columns)
        if not devices:
            empty = QLabel("No available sound outputs", self._scroll)
            empty.setProperty("class", "output-empty")
            self._grid.addWidget(empty, 0, 0)
        rows = max(1, min(self.config.max_rows, (len(devices) + self.config.columns - 1) // self.config.columns))
        self._scroll.setFixedHeight(rows * self.config.button_size + (rows - 1) * self._grid.spacing() + 2)

    def _select_device(self, device_id: str, checked: bool = False) -> None:
        if self._service and self._service.set_default_device(device_id):
            self.refresh_state()
