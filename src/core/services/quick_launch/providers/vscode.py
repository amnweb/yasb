import json
import logging
import os
import sqlite3
import urllib.parse
from pathlib import Path
from typing import Any

from core.services.quick_launch.base_provider import (
    BaseProvider,
    ProviderResult,
)
from core.services.quick_launch.fuzzy import fuzzy_score
from core.services.quick_launch.providers.resources.icons import (
    ICON_CODE,
    ICON_FILE,
    ICON_FOLDER,
    ICON_IMAGE,
    ICON_TEXT,
    ICON_VSCODE,
)
from core.services.vscode.get_vscode_state_db_path import get_state_db_path
from core.utils.shell_utils import shell_open
from core.utils.win32.constants import SW_HIDE

_EXT_ICON_MAP: dict[str, str] = {}
for _icon, _exts in (
    (
        ICON_TEXT,
        (".txt", ".log", ".md", ".rtf", ".csv", ".ini", ".cfg", ".yaml", ".yml", ".toml", ".json", ".xml", ".env"),
    ),
    (
        ICON_IMAGE,
        (".png", ".jpg", ".jpeg", ".gif", ".bmp", ".svg", ".webp", ".ico"),
    ),
    (
        ICON_CODE,
        (
            ".py",
            ".pyw",
            ".js",
            ".mjs",
            ".cjs",
            ".d.ts",
            ".ts",
            ".tsx",
            ".jsx",
            ".c",
            ".cpp",
            ".cc",
            ".cxx",
            ".h",
            ".hpp",
            ".cs",
            ".java",
            ".class",
            ".go",
            ".rs",
            ".rb",
            ".php",
            ".html",
            ".htm",
            ".css",
            ".scss",
            ".sass",
            ".less",
            ".sh",
            ".bash",
            ".zsh",
            ".bat",
            ".cmd",
            ".ps1",
            ".psm1",
            ".psd1",
            ".sql",
            ".vue",
            ".svelte",
            ".dart",
            ".swift",
            ".kt",
            ".kts",
        ),
    ),
):
    for _ext in _exts:
        _EXT_ICON_MAP[_ext] = _icon


def _get_vscode_icon(name: str, is_folder: bool) -> str:
    if is_folder:
        return ICON_FOLDER
    ext = os.path.splitext(name)[1].lower()
    return _EXT_ICON_MAP.get(ext, ICON_FILE)


class VSCodeProvider(BaseProvider):
    """Search and launch recently opened projects and files in VSCode."""

    name = "vscode"
    display_name = "VSCode"
    input_placeholder = "Search VSCode recents..."
    icon = ICON_VSCODE

    def __init__(self, config: dict[str, Any] | None = None):
        super().__init__(config)
        state_storage_path = self.config.get("state_storage_path", "")
        if not state_storage_path:
            state_storage_path = get_state_db_path()
        self._state_file_path = state_storage_path
        self._cached_stamp: tuple[tuple[int, int], tuple[int, int] | None] | None = None
        self._cached_recents: list[dict[str, Any]] = []

    def _state_stamp(self) -> tuple[tuple[int, int], tuple[int, int] | None] | None:
        try:
            db_stat = os.stat(self._state_file_path)
        except OSError:
            return None
        wal_stamp: tuple[int, int] | None = None
        try:
            wal_stat = os.stat(self._state_file_path + "-wal")
            wal_stamp = (wal_stat.st_mtime_ns, wal_stat.st_size)
        except OSError:
            pass
        return (db_stat.st_mtime_ns, db_stat.st_size), wal_stamp

    def _get_recents(self) -> list[dict[str, Any]]:
        stamp = self._state_stamp()
        if stamp is None:
            self._cached_stamp = None
            self._cached_recents = []
            return []

        if self._cached_stamp == stamp:
            return self._cached_recents

        try:
            uri = f"file:{self._state_file_path}?mode=ro"
            conn = sqlite3.connect(uri, uri=True)
            cursor = conn.cursor()
            cursor.execute("SELECT value FROM ItemTable WHERE key = 'history.recentlyOpenedPathsList'")
            row = cursor.fetchone()
            conn.close()

            if row and row[0]:
                data = json.loads(row[0])
                if "entries" in data:
                    self._cached_stamp = stamp
                    self._cached_recents = data["entries"]
                    return self._cached_recents
        except Exception as e:
            logging.error("Failed to read VSCode recents: %s", e)

        return []

    def get_results(self, text: str, **kwargs: Any) -> list[ProviderResult]:
        query = self.get_query_text(text).lower()
        cancel_event = kwargs.get("cancel_event")

        recents = self._get_recents()
        results: list[ProviderResult] = []

        scored_items: list[tuple[float, bool, str, str, Path, str]] = []

        for entry in recents:
            if cancel_event and cancel_event.is_set():
                break

            uri = entry.get("fileUri") or entry.get("folderUri") or (entry.get("workspace", {}).get("configPath"))
            if not uri:
                continue

            is_folder = "folderUri" in entry or "workspace" in entry

            unquoted = urllib.parse.unquote(uri)
            if unquoted.startswith("file:///"):
                unquoted = unquoted[8:]
            elif unquoted.startswith("vscode-remote://"):
                unquoted = unquoted.replace("vscode-remote://", "")

            path = Path(unquoted)
            name = entry.get("label") or path.name

            score: float = 0
            if query:
                query_words = query.split()
                path_lower = str(path).lower()
                name_lower = name.lower()

                # Fuzzy scores
                fs_name = fuzzy_score(query, name)
                fs_path = fuzzy_score(query, str(path))

                # If query has spaces, try without spaces for subsequence match
                query_no_spaces = query.replace(" ", "")
                fs_name_ns = fuzzy_score(query_no_spaces, name)
                fs_path_ns = fuzzy_score(query_no_spaces, str(path))

                highest_fs = max((fs_name or 0), (fs_path or 0), (fs_name_ns or 0) - 0.5, (fs_path_ns or 0) - 0.5)

                # Check keyword matching
                has_all_words = all(word in name_lower or word in path_lower for word in query_words)
                has_exact = query in name_lower or query in path_lower

                if highest_fs > 0:
                    score = highest_fs
                elif has_exact:
                    score = 2.5
                elif has_all_words:
                    score = 1.0
                else:
                    continue

            scored_items.append((score, is_folder, uri, unquoted, path, name))

        if query:
            # Sort by score descending, then keep original recency order
            scored_items.sort(key=lambda x: x[0], reverse=True)

        if query:
            # Flat list sorted by score when searching
            for score, is_folder, uri, unquoted, path, name in scored_items:
                if len(results) >= self.max_results:
                    break
                action_data = {"uri": uri, "is_folder": is_folder}
                icon = _get_vscode_icon(name, is_folder)
                results.append(
                    ProviderResult(
                        title=name,
                        description=str(path),
                        icon_path=icon,
                        provider=self.name,
                        action_data=action_data,
                    )
                )
        else:
            folders = [item for item in scored_items if item[1]]
            files = [item for item in scored_items if not item[1]]

            def _append_group(group: list[tuple[float, bool, str, str, Path, str]], label: str) -> None:
                if not group:
                    return
                results.append(ProviderResult(title=label, provider=self.name, is_separator=True))
                for _score, is_folder, uri, _unquoted, path, name in group:
                    if len(results) >= self.max_results:
                        break
                    action_data = {"uri": uri, "is_folder": is_folder}
                    icon = _get_vscode_icon(name, is_folder)
                    results.append(
                        ProviderResult(
                            title=name,
                            description=str(path),
                            icon_path=icon,
                            provider=self.name,
                            action_data=action_data,
                        )
                    )

            _append_group(folders, "Folders & Workspaces")
            _append_group(files, "Files")

        return results

    def execute(self, result: ProviderResult) -> bool | None:
        uri = result.action_data.get("uri")
        is_folder = result.action_data.get("is_folder")
        if not uri:
            return False

        try:
            flag = "--folder-uri" if is_folder else "--file-uri"
            shell_open("code", parameters=f"{flag} {uri}", show_cmd=SW_HIDE)
            return True
        except Exception as e:
            logging.error("Failed to open VSCode: %s", e)
            return False
