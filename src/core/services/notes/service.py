"""Persistent quick-notes store service exposed to QML."""

from datetime import datetime
from pathlib import Path
from typing import Any

from PyQt6.QtCore import QObject, pyqtProperty, pyqtSignal, pyqtSlot
from PyQt6.QtGui import QGuiApplication

from core.utils.json_store import (
    BatchedJsonWriter,
    atomic_write_json,
    coerce_positive_int,
    coerce_str,
    load_json_list,
    resolve_data_path,
)
from core.utils.qml import qml_property

DEFAULT_NOTES_FILE = "services/notes/notes.json"


class NotesStore(QObject):
    """Persistent notes list with clipboard copy and batched atomic JSON storage."""

    notesChanged = pyqtSignal()
    dataPathChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None, *, data_path: str = "") -> None:
        super().__init__(parent)
        self._data_path = data_path
        self._path = self._resolve_path()
        self._notes: list[dict[str, Any]] = []
        self._next_id = 1
        self._writer = BatchedJsonWriter(self, self._save_now)
        self._load()

    def _resolve_path(self) -> Path:
        return resolve_data_path(self._data_path, DEFAULT_NOTES_FILE)

    def _file_path(self) -> Path:
        return self._path

    def _load(self) -> None:
        self._writer.cancel()
        items = load_json_list(self._path)
        notes: list[dict[str, Any]] = []
        seen_ids: set[int] = set()
        max_id = 0
        for item in items:
            raw_text = item.get("text")
            if raw_text is None:
                raw_text = item.get("note")
            text = coerce_str(raw_text)
            if not text.strip():
                continue
            note_id = coerce_positive_int(item.get("id"), seen_ids, max_id + 1)
            max_id = max(max_id, note_id)
            raw_created = item.get("createdAt")
            if raw_created is None:
                raw_created = item.get("timestamp")
            timestamp = coerce_str(raw_created)
            notes.append(
                {
                    "id": note_id,
                    "text": text,
                    "createdAt": timestamp,
                    "updatedAt": coerce_str(item.get("updatedAt"), timestamp),
                }
            )
        self._notes = notes
        self._next_id = max_id + 1

    def _save_now(self) -> bool:
        return atomic_write_json(self._path, self._notes)

    def _commit(self) -> None:
        self._writer.mark_dirty()
        self.notesChanged.emit()

    @pyqtProperty(str, notify=dataPathChanged)
    def dataPath(self) -> str:
        return self._data_path

    @dataPath.setter
    def dataPath(self, path: str) -> None:
        if path == self._data_path:
            return
        self._writer.flush()
        self._data_path = path
        self._path = self._resolve_path()
        self._load()
        self.dataPathChanged.emit()
        self.notesChanged.emit()

    @qml_property(int, notify=notesChanged)
    def count(self) -> int:
        return len(self._notes)

    @qml_property("QVariantList", notify=notesChanged)
    def notes(self) -> list[dict[str, Any]]:
        return list(self._notes)

    @pyqtSlot(str, result=int)
    def add(self, text: str) -> int:
        """Prepend a new note and return its id, or -1 if blank."""
        if not text.strip():
            return -1
        note_id = self._next_id
        self._next_id += 1
        now = datetime.now().isoformat(timespec="seconds")
        self._notes.insert(
            0,
            {
                "id": note_id,
                "text": text.strip(),
                "createdAt": now,
                "updatedAt": now,
            },
        )
        self._commit()
        return note_id

    @pyqtSlot(int, str, result=bool)
    def update(self, note_id: int, text: str) -> bool:
        """Update an existing note's text."""
        cleaned = text.strip()
        if not cleaned:
            return False
        for note in self._notes:
            if note["id"] == note_id:
                if note["text"] == cleaned:
                    return True
                note["text"] = cleaned
                note["updatedAt"] = datetime.now().isoformat(timespec="seconds")
                self._commit()
                return True
        return False

    @pyqtSlot(int, result=bool)
    def delete(self, note_id: int) -> bool:
        """Delete a note by id."""
        for idx, note in enumerate(self._notes):
            if note["id"] == note_id:
                self._notes.pop(idx)
                self._commit()
                return True
        return False

    @pyqtSlot(int, result=bool)
    def copy(self, note_id: int) -> bool:
        """Copy a note's text to the system clipboard."""
        for note in self._notes:
            if note["id"] == note_id:
                clipboard = QGuiApplication.clipboard()
                if clipboard is None:
                    return False
                clipboard.setText(note["text"])
                return True
        return False

    @pyqtSlot()
    def flush(self) -> None:
        """Flush any queued disk write immediately."""
        self._writer.flush()
