"""
Pin Manager for Taskbar Widget

Handles all pinned application functionality including:
- Loading/saving pinned apps from/to JSON file
- Icon caching and management
- App identification (AUMID, exe path, explorer folders)
- Launching pinned applications
"""

import json
import logging
import os
import shlex
import subprocess
from ctypes import WinError
from pathlib import Path
from typing import Any, TypedDict

from core.services.taskbar.pin_context import (
    WindowContext,
    collect_window_context,
    ensure_command_line,
)
from core.services.taskbar.shortcut_resolver import (
    extract_appname_from_cmdline,
    extract_title_from_cmdline,
    find_app_shortcut,
    find_shortcut_by_aumid,
    find_shortcut_by_name,
    normalized_targets,
)
from core.utils.icons.sources import AppIcon, FileIcon, IconSource
from core.utils.system import app_data_path
from core.utils.win32.bindings.kernel32 import GetLastError
from core.utils.win32.bindings.shell32 import read_shortcut, shell_execute
from core.utils.win32.bindings.user32 import FindWindowEx, get_window_thread_process_id
from core.utils.win32.utils import get_app_name_from_aumid


class _AppsCache(TypedDict):
    data: dict[str, Any] | None
    file_path: str | None
    mtime: float | None


class PinManager:
    """
    Manages pinned applications for the taskbar widget.
    """

    # Global cache for pinned apps data (shared across all PinManager instances)
    _apps_global_cache: _AppsCache = {
        "data": None,  # {"pinned_apps": {}, "pinned_order": []}
        "file_path": None,
        "mtime": None,  # Last modification time for cache invalidation
    }

    # Cache: normalized exe path -> shortcut .lnk file path
    _shortcut_cache: dict[str, str] = {}

    # Cache: normalized shortcut display name -> shortcut path
    _shortcut_name_cache: dict[str, str] = {}

    @staticmethod
    def _parse_unique_id(unique_id: str) -> tuple[str, str, str]:
        """
        Parse unique_id into (type, value, args) tuple.

        Examples:
            'path:C:\\...\\app.exe' -> ('path', 'C:\\...\\app.exe', '')
            'path:C:\\...\\mmc.exe|eventvwr.msc' -> ('path', 'C:\\...\\mmc.exe', 'eventvwr.msc')
            'aumid:Microsoft.App' -> ('aumid', 'Microsoft.App', '')
            'explorer:C:\\folder' -> ('explorer', 'C:\\folder', '')
            'explorer:shell:RecycleBinFolder' -> ('explorer', 'shell:RecycleBinFolder', '')
            'explorer:::{645FF040-...}' -> ('explorer', '::{645FF040-...}', '')
        """
        if ":" in unique_id:
            type_prefix, value_with_args = unique_id.split(":", 1)
            # Check for command line args after pipe
            if "|" in value_with_args:
                value, args = value_with_args.split("|", 1)
                return type_prefix, value, args
            return type_prefix, value_with_args, ""
        return "unknown", unique_id, ""

    def __init__(self):
        """Initialize the pin manager."""
        self.pinned_apps: dict[str, dict[str, str]] = {}
        self.pinned_order: list[str] = []

    @staticmethod
    def get_path_for_pinned_app(unique_id: str) -> str | None:
        """Get the exe path for a pinned app from its unique_id."""
        id_type, value, _ = PinManager._parse_unique_id(unique_id)
        if id_type == "path":
            return value
        elif id_type == "explorer":
            # Use environment variable to get the correct Windows directory
            windows_dir = os.environ.get("SystemRoot") or os.environ.get("WINDIR") or "C:\\Windows"
            return os.path.join(windows_dir, "explorer.exe")
        return None

    def icon_source(self, unique_id: str, metadata: dict[str, str] | None = None) -> IconSource | None:
        """What a pinned app's icon is taken from: a Store app's ID, else the shortcut the pin launches (as Windows
        does for its own pins), else its exe, tool file or folder. metadata defaults to the pin's stored data."""
        id_type, value, args = self._parse_unique_id(unique_id)
        if id_type == "aumid":
            return AppIcon(value)
        shortcut_path = (metadata if metadata is not None else self.pinned_apps.get(unique_id, {})).get("shortcut_path")
        if shortcut_path and os.path.isfile(shortcut_path):
            return FileIcon(shortcut_path)
        if id_type == "explorer":
            return FileIcon(value)
        if id_type == "path":
            return FileIcon(self._tool_file(args) or value)
        return None

    @staticmethod
    def _tool_file(args: str) -> str | None:
        """The .msc or .cpl file a pinned mmc.exe or rundll32.exe tool opens; it carries the tool's icon."""
        if not args:
            return None
        system32 = os.path.join(os.environ.get("SystemRoot") or os.environ.get("WINDIR") or "C:\\Windows", "System32")
        try:
            tokens = shlex.split(args, posix=False)
        except ValueError:
            tokens = args.split()
        for token in tokens:
            for part in token.strip('"').split(","):
                if part.lower().endswith((".msc", ".cpl")):
                    path = part if os.path.isabs(part) else os.path.join(system32, part)
                    if os.path.isfile(path):
                        return path
        return None

    @staticmethod
    def get_pinned_apps_file() -> Path:
        """Get the path to the pinned apps JSON file."""
        return app_data_path("services/taskbar/pins.json")

    def load_pinned_apps(self) -> None:
        """Load pinned apps from disk using global cache to avoid redundant file reads."""
        file_path = self.get_pinned_apps_file()

        try:
            should_reload = False

            if not file_path.exists():
                self.pinned_apps = {}
                self.pinned_order = []
                return

            current_mtime = file_path.stat().st_mtime
            if (
                PinManager._apps_global_cache["data"] is None
                or PinManager._apps_global_cache["file_path"] != str(file_path)
                or PinManager._apps_global_cache["mtime"] != current_mtime
            ):
                should_reload = True

            if should_reload:
                with open(file_path, encoding="utf-8") as f:
                    data = json.load(f)
                    PinManager._apps_global_cache["data"] = data
                    PinManager._apps_global_cache["file_path"] = str(file_path)
                    PinManager._apps_global_cache["mtime"] = current_mtime

            data = PinManager._apps_global_cache["data"] or {}
            self.pinned_apps = data.get("pinned_apps", {})
            self.pinned_order = data.get("pinned_order", [])

            PinManager._shortcut_cache.clear()
            for unique_id, metadata in self.pinned_apps.items():
                try:
                    id_type, value, _ = PinManager._parse_unique_id(unique_id)
                    exe_path = value if id_type == "path" else None
                    if not exe_path:
                        exe_path = metadata.get("path")

                    shortcut_path = metadata.get("shortcut_path")
                    if not exe_path or not shortcut_path or not os.path.exists(shortcut_path):
                        continue

                    # Skip caching for mmc.exe and rundll32.exe - they host different snap-ins
                    # Maybe revisit this later with more context and understanding
                    exe_name = Path(exe_path).stem.lower()
                    if exe_name not in ("mmc", "rundll32"):
                        for key in normalized_targets(exe_path):
                            PinManager._shortcut_cache[key] = shortcut_path
                except Exception:
                    continue

        except (json.JSONDecodeError, FileNotFoundError) as exc:
            logging.warning("Could not load pinned apps: %s", exc)
            self.pinned_apps = {}
            self.pinned_order = []
        except Exception as exc:
            logging.error("Error loading pinned apps: %s", exc)
            self.pinned_apps = {}
            self.pinned_order = []

    def save_pinned_apps(self) -> None:
        """Save pinned apps to disk and update global cache."""
        file_path = self.get_pinned_apps_file()
        try:
            data: dict[str, Any] = {
                "pinned_apps": self.pinned_apps,
                "pinned_order": self.pinned_order,
            }
            with open(file_path, "w", encoding="utf-8") as f:
                json.dump(data, f, indent=2, ensure_ascii=False)

            PinManager._apps_global_cache["data"] = data
            PinManager._apps_global_cache["file_path"] = str(file_path)
            PinManager._apps_global_cache["mtime"] = file_path.stat().st_mtime

        except Exception as exc:
            logging.error("Error saving pinned apps: %s", exc)

    @staticmethod
    def _resolve_pin_metadata(context: WindowContext, base_title: str | None = None) -> dict[str, str]:
        metadata: dict[str, str] = {}

        exe_path = context.exe_path
        aumid = context.aumid
        window_title = context.window_title
        process_name = context.process_name

        shortcut_path: str | None = None
        shortcut_name: str | None = None

        cmdline_text: str | None = None
        cmdline_app_name: str | None = None
        cmdline_title: str | None = None

        def ensure_cmdline_hints() -> None:
            nonlocal cmdline_text, cmdline_app_name, cmdline_title
            if cmdline_text is not None:
                return
            cmdline_text = ensure_command_line(context)
            if cmdline_text:
                cmdline_app_name = extract_appname_from_cmdline(cmdline_text)
                cmdline_title = extract_title_from_cmdline(cmdline_text)

        if exe_path and not aumid and not context.is_explorer and not context.explorer_path:
            for key in normalized_targets(exe_path):
                cached_shortcut = PinManager._shortcut_cache.get(key)
                if cached_shortcut:
                    if os.path.exists(cached_shortcut):
                        shortcut_path = cached_shortcut
                        shortcut_name = Path(cached_shortcut).stem
                        break
                    PinManager._shortcut_cache.pop(key, None)

            if not shortcut_path:
                ensure_cmdline_hints()
                candidate_names = [cmdline_title, cmdline_app_name, window_title, process_name]
                try:
                    candidate_names.append(Path(exe_path).stem if exe_path else None)
                except Exception:
                    pass

                filtered_candidates = [name for name in candidate_names if name]
                if filtered_candidates:
                    app_shortcut = find_app_shortcut(
                        exe_path,
                        candidate_names=filtered_candidates,
                        shortcut_cache=PinManager._shortcut_cache,
                    )
                    if app_shortcut:
                        shortcut_path, shortcut_name = app_shortcut
                    else:
                        fallback = find_shortcut_by_name(
                            filtered_candidates,
                            shortcut_name_cache=PinManager._shortcut_name_cache,
                        )
                        if fallback:
                            shortcut_path, shortcut_name = fallback
                            for key in normalized_targets(exe_path):
                                PinManager._shortcut_cache[key] = shortcut_path

        elif aumid and not shortcut_path:
            # AUMID apps can be either:
            # 1. UWP/PWA apps - have AUMIDs ending with !App, launch via shell:AppsFolder
            # 2. Win32 apps with AUMID (like Steam, Electron) - need shortcut to launch properly

            # FIRST: Try to find shortcut by AUMID (most reliable, same as Windows does)
            aumid_shortcut = find_shortcut_by_aumid(aumid)
            if aumid_shortcut:
                shortcut_path, shortcut_name = aumid_shortcut
            else:
                # If no shortcut found by AUMID, determine if this is Win32 app that needs shortcut
                # Key insight: All UWP/PWA apps end with !App, Win32 apps with AUMID do NOT
                # Examples:
                #   - YouTube PWA: www.youtube.com-54E21B02_pd8mbgmqs65xy!App -> ends with !App
                #   - TikTok Store PWA: BytedancePte.Ltd.TikTok_6yccndn6064se!App -> ends with !App
                #   - Calculator UWP: Microsoft.WindowsCalculator_8wekyb3d8bbwe!App -> ends with !App
                #   - Steam Win32: Valve.Steam.Client -> does NOT end with !App
                #   - Discord Electron: com.squirrel.Discord.Discord -> does NOT end with !App

                is_uwp_or_pwa = aumid and aumid.endswith("!App")

                # Only search for shortcuts if this is a Win32 app (no !App suffix)
                if not is_uwp_or_pwa and exe_path:
                    # This is a Win32 app with AUMID - search for shortcut by exe path
                    # First check cache
                    for key in normalized_targets(exe_path):
                        cached_shortcut = PinManager._shortcut_cache.get(key)
                        if cached_shortcut:
                            if os.path.exists(cached_shortcut):
                                shortcut_path = cached_shortcut
                                shortcut_name = Path(cached_shortcut).stem
                                break
                            PinManager._shortcut_cache.pop(key, None)

                    # If not in cache, search by name
                    if not shortcut_path:
                        ensure_cmdline_hints()
                        candidate_names = [cmdline_title, cmdline_app_name, window_title, process_name]
                        try:
                            candidate_names.append(Path(exe_path).stem if exe_path else None)
                        except Exception:
                            pass

                        filtered_candidates = [name for name in candidate_names if name]
                        if filtered_candidates:
                            app_shortcut = find_app_shortcut(
                                exe_path,
                                candidate_names=filtered_candidates,
                                shortcut_cache=PinManager._shortcut_cache,
                            )
                            if app_shortcut:
                                shortcut_path, shortcut_name = app_shortcut
                            else:
                                fallback = find_shortcut_by_name(
                                    filtered_candidates,
                                    shortcut_name_cache=PinManager._shortcut_name_cache,
                                )
                                if fallback:
                                    shortcut_path, shortcut_name = fallback
                                    for key in normalized_targets(exe_path):
                                        PinManager._shortcut_cache[key] = shortcut_path

        best_title = base_title or ""

        if shortcut_path:
            metadata["shortcut_path"] = shortcut_path
            if not shortcut_name:
                shortcut_name = Path(shortcut_path).stem

        # Title priority depends on whether we found a shortcut:
        # - With shortcut: shortcut_name > window_title > base_title (shortcut name is most reliable)
        # - Without shortcut (UWP apps): base_title > window_title (window_title can be tab/document name)
        # - Fallback: cmdline hints > process_name
        if shortcut_name:
            best_title = shortcut_name
        elif not aumid or not base_title:
            # For non-AUMID apps or if base_title is empty, prefer window_title
            if window_title:
                best_title = window_title
            elif base_title:
                best_title = base_title
            else:
                ensure_cmdline_hints()
                if cmdline_title:
                    best_title = cmdline_title
                elif cmdline_app_name:
                    best_title = cmdline_app_name
                elif process_name:
                    best_title = process_name
        else:
            # For AUMID apps without shortcut (UWP), prefer base_title over window_title
            if base_title:
                best_title = base_title
            elif window_title:
                best_title = window_title
            else:
                ensure_cmdline_hints()
                if cmdline_title:
                    best_title = cmdline_title
                elif cmdline_app_name:
                    best_title = cmdline_app_name
                elif process_name:
                    best_title = process_name

        if best_title:
            metadata["title"] = best_title
        return metadata

    @staticmethod
    def get_app_unique_id(hwnd: int, window_data: dict[str, Any]) -> str | None:
        context = collect_window_context(hwnd, window_data)
        return PinManager._unique_id(context) if context else None

    @staticmethod
    def get_app_identifier(
        hwnd: int, window_data: dict[str, Any], *, resolve_shortcut: bool = False
    ) -> tuple[str | None, dict[str, str]]:
        """
        Get a unique identifier for an app and its metadata.
        For File Explorer, includes the folder path or shell location in the unique_id to allow
        multiple pinned folders and special folders (e.g., Recycle Bin, This PC).
        Returns (unique_id, metadata_dict) or (None, {}) if unable to identify the app.
        """
        context = collect_window_context(hwnd, window_data)
        unique_id = PinManager._unique_id(context) if context else None
        if context is None or unique_id is None:
            return None, {}

        metadata: dict[str, str] = {"title": PinManager._app_display_name(hwnd, context)}
        if resolve_shortcut:
            enriched = PinManager._resolve_pin_metadata(context, metadata["title"])
            if "title" in enriched:
                metadata["title"] = enriched["title"]
            if "shortcut_path" in enriched:
                metadata["shortcut_path"] = enriched["shortcut_path"]
        if not metadata["title"]:
            metadata["title"] = context.window_title or context.process_name or metadata["title"]
        return unique_id, metadata

    @staticmethod
    def _unique_id(context: WindowContext) -> str | None:
        if context.aumid:
            return f"aumid:{context.aumid}"
        if context.explorer_path:
            return f"explorer:{context.explorer_path}"
        if not context.exe_path:
            logging.warning("Cannot create identifier for app - no AUMID, explorer path, or exe path found")
            return None
        normalized_paths = normalized_targets(context.exe_path)
        stable_path = normalized_paths[1] if len(normalized_paths) > 1 else context.exe_path
        host_args = PinManager._host_arguments(context)
        return f"path:{stable_path}|{host_args}" if host_args else f"path:{stable_path}"

    @staticmethod
    def _host_arguments(context: WindowContext) -> str | None:
        # mmc.exe and rundll32.exe host many different tools (Device Manager, Services, Control Panel
        # applets), so only their arguments tell those apps apart
        if not (context.exe_path or "").lower().endswith(("mmc.exe", "rundll32.exe")):
            return None
        try:
            cmd_text = ensure_command_line(context)
        except Exception as exc:
            logging.warning("Could not get command line args: %s", exc)
            return None
        if not cmd_text:
            return None
        if cmd_text.startswith('"'):
            end_quote = cmd_text.find('"', 1)
            return cmd_text[end_quote + 1 :].strip() if end_quote != -1 else None
        parts = cmd_text.split(None, 1)
        return parts[1] if len(parts) > 1 else None

    @staticmethod
    def get_app_name(hwnd: int, window_data: dict[str, Any]) -> str:
        """The name Windows shows for a window's app: a File Explorer window's folder, else its Store app's or exe's
        name, else the window's title."""
        context = collect_window_context(hwnd, window_data)
        if context is None:
            return ""
        if context.is_explorer:
            return context.window_title or ""
        return PinManager._lookup_app_name(hwnd, context) or context.window_title or context.process_name or ""

    @staticmethod
    def _app_display_name(hwnd: int, context: WindowContext) -> str:
        name: str | None = None
        if context.is_explorer:
            name = context.window_title
        elif not context.aumid:
            name = context.window_title or context.process_name
        if not name:
            name = PinManager._lookup_app_name(hwnd, context)
        return name or context.window_title or context.process_name or ""

    @staticmethod
    def _lookup_app_name(hwnd: int, context: WindowContext) -> str | None:
        from core.utils.win32.utils import get_app_name_from_pid

        try:
            if context.aumid:
                name = get_app_name_from_aumid(context.aumid)
                if name:
                    return name
            pid = PinManager._name_source_pid(hwnd, context)
            return get_app_name_from_pid(pid) if pid else None
        except Exception as e:
            logging.warning("Error resolving app name: %s", e)
            return None

    @staticmethod
    def _name_source_pid(hwnd: int, context: WindowContext) -> int | None:
        # Store apps run inside ApplicationFrameHost.exe; the app's own process owns the CoreWindow child
        pid = context.base_pid
        if pid and context.exe_path and "ApplicationFrameHost.exe" in context.exe_path:
            try:
                child = FindWindowEx(hwnd, 0, "Windows.UI.Core.CoreWindow", None)
                if child:
                    _, child_pid = get_window_thread_process_id(child)
                    if child_pid:
                        return child_pid
            except Exception:
                pass
        return pid

    def pin_app(self, hwnd: int, window_data: dict[str, Any], position: int = -1) -> str | None:
        """
        Pin an application to the taskbar (pinned apps are global across all monitors).
        """
        try:
            unique_id, metadata = self.get_app_identifier(hwnd, window_data, resolve_shortcut=True)

            # Check if we got a valid identifier
            if not unique_id or not metadata:
                logging.warning("Cannot pin app - unable to determine valid identifier")
                return None

            self._add_pin(unique_id, metadata, position)
            return unique_id

        except Exception as e:
            logging.error("Error pinning app: %s", e)
            return None

    def pin_app_id(self, app_id: str, title: str = "", shortcut_path: str = "", position: int = -1) -> str | None:
        """
        Pin an app by its id, without a window. A title or shortcut left out is looked up.
        Returns the id it is pinned under, the one its windows will have, or None if it can't be pinned.
        """
        try:
            context = self._context_from_id(app_id, title)
            unique_id = self._unique_id(context) if context else None
            if context is None or unique_id is None:
                logging.warning("Cannot pin %s - not the id of an app", app_id)
                return None

            # Only the arguments tell the tools of a host such as mmc.exe apart, so its shortcuts can't be searched
            _, _, args = self._parse_unique_id(app_id)
            if args and context.exe_path:
                unique_id = f"{unique_id}|{args}"
            metadata: dict[str, str] = {}
            if shortcut_path and os.path.isfile(shortcut_path):
                metadata = {"title": Path(shortcut_path).stem, "shortcut_path": shortcut_path}
            elif not args:
                name = get_app_name_from_aumid(context.aumid) if context.aumid and not title else None
                metadata = self._resolve_pin_metadata(context, name)
            metadata["title"] = title or metadata.get("title") or context.process_name

            self._add_pin(unique_id, metadata, position)
            return unique_id

        except Exception as e:
            logging.error("Error pinning app %s: %s", app_id, e)
            return None

    @staticmethod
    def _context_from_id(app_id: str, title: str) -> WindowContext | None:
        """What a window of the app with this id would report, or None when no app can have it."""
        id_type, value, _ = PinManager._parse_unique_id(app_id)
        exe_path = aumid = explorer_path = None
        name = value
        if not value:
            return None
        if id_type == "aumid":
            aumid = value
        elif id_type == "explorer":
            explorer_path = value
            name = Path(value).name or value
        elif id_type == "path" and os.path.isabs(value):
            exe = PinManager._installed_exe(Path(value))
            if exe is None:
                return None
            # As Windows spells it for a running process, or the app's windows would not match the pin
            exe_path = str(exe.resolve())
            name = exe.stem
        else:
            return None
        return WindowContext(
            hwnd=0,
            exe_path=exe_path,
            aumid=aumid,
            base_pid=None,
            process_name=name,
            window_title=title,
            is_explorer=explorer_path is not None,
            explorer_path=explorer_path,
        )

    @staticmethod
    def _installed_exe(path: Path) -> Path | None:
        """The exe at this path, or the one in a version folder below it that has this path as its id."""
        if path.parent.is_dir():
            for folder in path.parent.iterdir():
                exe = folder / path.name
                if os.path.normcase(path) in normalized_targets(str(exe))[1:] and exe.is_file():
                    return exe
        return path if path.is_file() else None

    def _add_pin(self, unique_id: str, metadata: dict[str, str], position: int) -> None:
        self.pinned_apps[unique_id] = metadata

        # Handle position in pinned_order
        if unique_id in self.pinned_order:
            # Already in order, move it to the new position if specified
            if position >= 0:
                self.pinned_order.remove(unique_id)
                position = max(0, min(position, len(self.pinned_order)))
                self.pinned_order.insert(position, unique_id)
        else:
            # New app, add at specified position
            if position >= 0:
                position = max(0, min(position, len(self.pinned_order)))
                self.pinned_order.insert(position, unique_id)
            else:
                self.pinned_order.append(unique_id)

        self.save_pinned_apps()

    def unpin(self, unique_id: str) -> None:
        """Unpin an app by its unique id."""
        if self.pinned_apps.pop(unique_id, None) is None:
            return
        if unique_id in self.pinned_order:
            self.pinned_order.remove(unique_id)
        self.save_pinned_apps()

    def update_pinned_order(self, new_order: list[str]) -> None:
        """Update the pinned order."""
        if new_order != self.pinned_order:
            self.pinned_order = new_order
            self.save_pinned_apps()

    @staticmethod
    def _launch_exe(exe_path: str, arguments: str = "", working_dir: str | None = None) -> None:
        """Launch an executable with subprocess, with UAC elevation if needed."""
        # Validate working directory
        if not working_dir or not os.path.exists(working_dir):
            working_dir = os.path.dirname(exe_path)

        if not os.path.exists(working_dir):
            working_dir = None

        try:
            cmd = [exe_path]
            if arguments:
                try:
                    # Use shlex to split arguments, then strip quotes from each arg
                    parsed_args = shlex.split(arguments, posix=False)
                    # Remove surrounding quotes if shlex preserved them
                    cleaned_args = [arg.strip('"') for arg in parsed_args]
                    cmd.extend(cleaned_args)
                except ValueError:
                    # Fallback to simple split if shlex fails
                    cmd.extend(arguments.split())

            subprocess.Popen(
                cmd,
                cwd=working_dir,
                creationflags=subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP,
                close_fds=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
        except OSError as e:
            # Check if elevation is required (WinError 740)
            if e.winerror == 740:
                if shell_execute(exe_path, "runas", arguments, working_dir) <= 32:
                    shell_error = WinError(GetLastError())
                    logging.error("Failed to launch with elevation: %s", shell_error)
                    raise shell_error
            else:
                raise

    def launch_pinned_app(self, unique_id: str, extra_arguments: str = "") -> None:
        """
        Launch a pinned application completely detached from the parent process.
        """
        try:
            id_type, value, cmdline_args = PinManager._parse_unique_id(unique_id)

            # Use the unique_id as-is to look up metadata
            # Each pinned entry (including AUMID variants like Firefox Private) has its own metadata
            metadata = self.pinned_apps.get(unique_id, {})
            shortcut_path = metadata.get("shortcut_path")

            # Launch AUMID apps (UWP) unless a shortcut override exists
            if id_type == "aumid" and not shortcut_path:
                # Prefer shell:AppsFolder for plain launches to avoid falling back to default browser
                try:
                    if extra_arguments:
                        os.startfile(value, arguments=extra_arguments)
                    else:
                        os.startfile(f"shell:AppsFolder\\{value}")
                    return
                except Exception:
                    try:
                        if extra_arguments:
                            os.startfile(f"shell:AppsFolder\\{value}", arguments=extra_arguments)
                        else:
                            os.startfile(f"shell:AppsFolder\\{value}")
                        return
                    except Exception:
                        if extra_arguments:
                            os.startfile(value, arguments=extra_arguments)
                        else:
                            os.startfile(value)
                        return

            if id_type == "aumid" and shortcut_path and os.path.exists(shortcut_path) and not extra_arguments:
                os.startfile(shortcut_path)
                return

            # Launch File Explorer folders and special shell locations
            # This handles both regular file paths (C:\folder) and shell: URLs (shell:RecycleBinFolder)
            if id_type == "explorer":
                os.startfile(value)
                return

            # Determine target exe and arguments from shortcut or direct path
            target = None
            arguments = ""
            working_dir = None

            if shortcut_path and os.path.exists(shortcut_path):
                # Read shortcut properties to get target and args
                shortcut = read_shortcut(shortcut_path)
                if shortcut is not None:
                    target = shortcut.target
                    arguments = shortcut.arguments
                    working_dir = shortcut.working_directory

            # Fallback to direct exe path if shortcut didn't provide target
            if not target and id_type == "path" and os.path.exists(value):
                target = value

            # If we have command line args from the unique_id (e.g., mmc.exe with .msc file), prefer them
            if cmdline_args:
                if id_type == "path" and os.path.exists(value):
                    target = value
                if arguments and arguments not in cmdline_args:
                    arguments = f"{cmdline_args} {arguments}".strip()
                else:
                    arguments = cmdline_args

            if target:
                # Combine shortcut arguments with extra arguments
                all_args = f"{arguments} {extra_arguments}".strip()
                PinManager._launch_exe(target, all_args, working_dir)
            else:
                logging.warning("Cannot launch app %s - no valid target", unique_id)

        except Exception as e:
            logging.error("Error launching pinned app: %s", e)
