"""Persistent Todo list service exposed to QML."""

from datetime import datetime
from pathlib import Path
from typing import Any

from PyQt6.QtCore import QObject, pyqtProperty, pyqtSignal, pyqtSlot

from core.utils.json_store import (
    BatchedJsonWriter,
    atomic_write_json,
    coerce_positive_int,
    coerce_str,
    load_json_list,
    resolve_data_path,
)
from core.utils.qml import qml_property

DEFAULT_TODO_FILE = "services/todo/tasks.json"


class TodoList(QObject):
    """Persistent task list with filtering and batched atomic JSON storage."""

    tasksChanged = pyqtSignal()
    filterChanged = pyqtSignal()
    dataPathChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None, *, data_path: str = "") -> None:
        super().__init__(parent)
        self._data_path = data_path
        self._path = self._resolve_path()
        self._filter = "all"
        self._tasks: list[dict[str, Any]] = []
        self._completed_count = 0
        self._next_id = 1
        self._next_order = 0
        self._writer = BatchedJsonWriter(self, self._save_now)
        self._load()

    def _resolve_path(self) -> Path:
        return resolve_data_path(self._data_path, DEFAULT_TODO_FILE)

    def _file_path(self) -> Path:
        return self._path

    def _load(self) -> None:
        self._writer.cancel()
        items = load_json_list(self._path)
        tasks: list[dict[str, Any]] = []
        seen_ids: set[int] = set()
        max_id = 0
        max_order = -1
        completed_count = 0
        for index, item in enumerate(items):
            title = coerce_str(item.get("title")).strip()
            if not title:
                continue
            task_id = coerce_positive_int(item.get("id"), seen_ids, max_id + 1)
            max_id = max(max_id, task_id)
            completed = bool(item.get("completed", False))
            if completed:
                completed_count += 1
            raw_order = item.get("order")
            order = raw_order if isinstance(raw_order, int) and not isinstance(raw_order, bool) else index
            max_order = max(max_order, order)
            raw_created = item.get("createdAt")
            if raw_created is None:
                raw_created = item.get("created_at")
            tasks.append(
                {
                    "id": task_id,
                    "title": title,
                    "description": coerce_str(item.get("description")),
                    "category": coerce_str(item.get("category"), "default").strip() or "default",
                    "createdAt": coerce_str(raw_created),
                    "completed": completed,
                    "order": order,
                }
            )
        self._tasks = tasks
        self._completed_count = completed_count
        self._next_id = max_id + 1
        self._next_order = max_order + 1

    def _save_now(self) -> bool:
        return atomic_write_json(self._path, self._tasks)

    def _commit(self) -> None:
        self._writer.mark_dirty()
        self.tasksChanged.emit()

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
        self.tasksChanged.emit()

    @qml_property(str, notify=filterChanged)
    def filterMode(self) -> str:
        return self._filter

    @qml_property(int, notify=tasksChanged)
    def count(self) -> int:
        return len(self._tasks)

    @qml_property(int, notify=tasksChanged)
    def completedCount(self) -> int:
        return self._completed_count

    @qml_property(int, notify=tasksChanged)
    def pendingCount(self) -> int:
        return len(self._tasks) - self._completed_count

    @qml_property("QVariantList", notify=tasksChanged)
    def tasks(self) -> list[dict[str, Any]]:
        mode = self._filter
        if mode == "all":
            return list(self._tasks)
        if mode == "pending":
            return [task for task in self._tasks if not task["completed"]]
        if mode == "completed":
            return [task for task in self._tasks if task["completed"]]
        category = mode.removeprefix("category:")
        return [task for task in self._tasks if task["category"] == category]

    @pyqtSlot(str, result=int)
    @pyqtSlot(str, str, result=int)
    @pyqtSlot(str, str, str, result=int)
    def add(self, title: str, description: str = "", category: str = "default") -> int:
        """Add a new task and return its id, or -1 if title is blank."""
        cleaned = title.strip()
        if not cleaned:
            return -1
        task_id = self._next_id
        self._next_id += 1
        order = self._next_order
        self._next_order += 1
        self._tasks.append(
            {
                "id": task_id,
                "title": cleaned,
                "description": description.strip(),
                "category": category.strip() or "default",
                "createdAt": datetime.now().isoformat(timespec="seconds"),
                "completed": False,
                "order": order,
            }
        )
        self._commit()
        return task_id

    @pyqtSlot(int, result=bool)
    def toggle(self, task_id: int) -> bool:
        """Toggle completion state for task_id."""
        for task in self._tasks:
            if task["id"] == task_id:
                new_state = not task["completed"]
                task["completed"] = new_state
                self._completed_count += 1 if new_state else -1
                self._commit()
                return True
        return False

    @pyqtSlot(int, str, result=bool)
    @pyqtSlot(int, str, str, result=bool)
    @pyqtSlot(int, str, str, str, result=bool)
    def update(self, task_id: int, title: str, description: str = "", category: str = "default") -> bool:
        """Update an existing task's fields."""
        cleaned = title.strip()
        if not cleaned:
            return False
        new_description = description.strip()
        new_category = category.strip() or "default"
        for task in self._tasks:
            if task["id"] == task_id:
                if (
                    task["title"] == cleaned
                    and task["description"] == new_description
                    and task["category"] == new_category
                ):
                    return True
                task["title"] = cleaned
                task["description"] = new_description
                task["category"] = new_category
                self._commit()
                return True
        return False

    @pyqtSlot(int, result=bool)
    def delete(self, task_id: int) -> bool:
        """Delete a task by id."""
        for idx, task in enumerate(self._tasks):
            if task["id"] == task_id:
                if task["completed"]:
                    self._completed_count -= 1
                self._tasks.pop(idx)
                self._commit()
                return True
        return False

    @pyqtSlot(result=int)
    def clearCompleted(self) -> int:
        """Remove all completed tasks and return the number removed."""
        if self._completed_count == 0:
            return 0
        removed = self._completed_count
        self._tasks = [task for task in self._tasks if not task["completed"]]
        self._completed_count = 0
        self._commit()
        return removed

    @pyqtSlot(str)
    def filter(self, mode: str) -> None:
        """Set the active task filter ('all', 'pending', 'completed', or a category)."""
        normalized = mode.strip() or "all"
        if normalized == self._filter:
            return
        self._filter = normalized
        self.filterChanged.emit()
        self.tasksChanged.emit()

    @pyqtSlot()
    def flush(self) -> None:
        """Flush any queued disk write immediately."""
        self._writer.flush()
