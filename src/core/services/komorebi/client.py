import json
import logging
import subprocess
from typing import Any, cast

type KomorebiNode = dict[str, Any]


def as_node(value: object) -> KomorebiNode | None:
    return cast(KomorebiNode, value) if isinstance(value, dict) else None


def as_list(value: object) -> list[Any] | None:
    return cast(list[Any], value) if isinstance(value, list) else None


def add_index(dictionary: KomorebiNode, dictionary_index: int) -> KomorebiNode:
    dictionary["index"] = dictionary_index
    return dictionary


class KomorebiClient:
    _instance: KomorebiClient | None = None

    def __new__(cls, *args: Any, **kwargs: Any) -> KomorebiClient:
        if cls._instance is None:
            cls._instance = super().__new__(cls)
        return cls._instance

    def __init__(self, komorebic_path: str = "komorebic.exe", timeout_secs: float = 0.5):
        if hasattr(self, "_komorebi_initialized"):
            return
        self._komorebi_initialized = True

        super().__init__()
        self._timeout_secs = timeout_secs
        self._komorebic_path = komorebic_path

    def query_state(self) -> KomorebiNode | None:
        try:
            # Capture stderr to avoid raw komorebic panics leaking to console
            output = subprocess.check_output(
                [self._komorebic_path, "state"],
                timeout=self._timeout_secs,
                stderr=subprocess.PIPE,
                creationflags=subprocess.CREATE_NO_WINDOW,
            )
            return as_node(json.loads(output))
        except subprocess.TimeoutExpired:
            logging.error("Komorebi state query timed out in %s seconds", self._timeout_secs)
            return None
        except json.JSONDecodeError, subprocess.CalledProcessError, OSError:
            return None

    def get_screens(self, state: KomorebiNode) -> list[KomorebiNode]:
        monitors = as_node(state.get("monitors")) if isinstance(state, dict) else None
        elements = as_list(monitors.get("elements")) if monitors is not None else None
        if elements is None:
            return []
        return [screen for item in elements if (screen := as_node(item)) is not None]

    def get_screen_by_hwnd(self, state: KomorebiNode, screen_hwnd: int) -> KomorebiNode | None:
        monitors = as_node(state.get("monitors")) if isinstance(state, dict) else None
        elements = as_list(monitors.get("elements")) if monitors is not None else None
        if elements is None:
            return None
        for i, item in enumerate(elements):
            screen = as_node(item)
            if screen is not None and screen.get("id") == screen_hwnd:
                return add_index(screen, i)
        return None

    def get_workspaces(self, screen: KomorebiNode) -> list[KomorebiNode]:
        workspaces = as_node(screen.get("workspaces")) if isinstance(screen, dict) else None
        elements = as_list(workspaces.get("elements")) if workspaces is not None else None
        if elements is None:
            return []
        return [add_index(workspace, i) for i, item in enumerate(elements) if (workspace := as_node(item)) is not None]

    def get_workspace_by_index(self, screen: KomorebiNode, workspace_index: int) -> KomorebiNode | None:
        if isinstance(workspace_index, bool) or not isinstance(workspace_index, int) or workspace_index < 0:
            return None
        workspaces = as_node(screen.get("workspaces")) if isinstance(screen, dict) else None
        elements = as_list(workspaces.get("elements")) if workspaces is not None else None
        if elements is None or workspace_index >= len(elements):
            return None
        workspace = as_node(elements[workspace_index])
        return add_index(workspace, workspace_index) if workspace is not None else None

    def get_focused_workspace(self, screen: KomorebiNode) -> KomorebiNode | None:
        workspaces = as_node(screen.get("workspaces")) if isinstance(screen, dict) else None
        if workspaces is None:
            return None
        return self.get_workspace_by_index(screen, workspaces.get("focused"))

    def activate_workspace(self, m_idx: int, ws_idx: int, wait: bool = False) -> None:
        args = [self._komorebic_path, "focus-monitor-workspace", str(m_idx), str(ws_idx)]
        if wait:
            try:
                subprocess.run(
                    args,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.PIPE,
                    timeout=self._timeout_secs,
                    creationflags=subprocess.CREATE_NO_WINDOW,
                )
            except subprocess.SubprocessError, FileNotFoundError:
                logging.exception("Failed to activate komorebi workspace")
        else:
            try:
                subprocess.Popen(
                    args,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                    creationflags=subprocess.CREATE_NO_WINDOW,
                )
            except subprocess.SubprocessError, FileNotFoundError:
                logging.exception("Failed to activate komorebi workspace (spawn)")

    def _spawn(self, *args: str, failure: str) -> None:
        try:
            subprocess.Popen(
                [self._komorebic_path, *args],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                creationflags=subprocess.CREATE_NO_WINDOW,
            )
        except subprocess.SubprocessError, FileNotFoundError:
            logging.exception(failure)

    def change_layout(self, m_idx: int, ws_idx: int, layout: str) -> None:
        self._spawn(
            "workspace-layout",
            str(m_idx),
            str(ws_idx),
            layout,
            failure=f"Failed to change layout of active workspace to {layout}",
        )

    def flip_layout(self, direction: str) -> None:
        self._spawn("flip-layout", direction, failure="Failed to flip komorebi layout")

    def focus_stack_window(self, w_idx: int) -> None:
        self._spawn("focus-stack-window", str(w_idx), failure="Failed to focus stack window")

    def cycle_stack(self, direction: str) -> None:
        self._spawn("cycle-stack", direction, failure="Failed to cycle komorebi stack")

    def get_focused_container(self, workspace: KomorebiNode, get_monocle: bool = True) -> KomorebiNode | None:
        if not isinstance(workspace, dict):
            return None
        if get_monocle:
            monocle_container = self.get_monocle_container(workspace)
            if monocle_container:
                return monocle_container
        containers_node = as_node(workspace.get("containers"))
        elements = as_list(containers_node.get("elements")) if containers_node is not None else None
        focused_index = containers_node.get("focused") if containers_node is not None else None
        if (
            elements is None
            or isinstance(focused_index, bool)
            or not isinstance(focused_index, int)
            or not 0 <= focused_index < len(elements)
        ):
            return None
        container = as_node(elements[focused_index])
        return add_index(container, focused_index) if container is not None else None

    def get_focused_window(self, container: KomorebiNode | None) -> KomorebiNode | None:
        if not isinstance(container, dict):
            return None
        windows_node = as_node(container.get("windows"))
        elements = as_list(windows_node.get("elements")) if windows_node is not None else None
        focused_index = windows_node.get("focused") if windows_node is not None else None
        if (
            elements is None
            or isinstance(focused_index, bool)
            or not isinstance(focused_index, int)
            or not 0 <= focused_index < len(elements)
        ):
            return None
        window = as_node(elements[focused_index])
        return add_index(window, focused_index) if window is not None else None

    def wait_until_subscribed_to_pipe(self, pipe_name: str):
        args = [self._komorebic_path, "subscribe", pipe_name]
        try:
            proc = subprocess.run(
                args, capture_output=True, timeout=self._timeout_secs, creationflags=subprocess.CREATE_NO_WINDOW
            )
        except FileNotFoundError as e:
            proc = subprocess.CompletedProcess(args, 1, b"", f"{self._komorebic_path}: {e.strerror}".encode())
        except subprocess.TimeoutExpired:
            proc = subprocess.CompletedProcess(args, 1, b"", b"Komorebi subscription timed out.")
        return proc.stderr, proc

    def get_containers(self, workspace: KomorebiNode, get_monocle: bool = True) -> list[KomorebiNode]:
        containers_node = as_node(workspace.get("containers")) if isinstance(workspace, dict) else None
        elements = as_list(containers_node.get("elements")) if containers_node is not None else None
        containers = (
            [add_index(container, i) for i, item in enumerate(elements) if (container := as_node(item)) is not None]
            if elements is not None
            else []
        )
        if get_monocle:
            monocle_container = self.get_monocle_container(workspace)
            if monocle_container is not None:
                containers.append(monocle_container)
        return containers

    def get_monocle_container(self, workspace: KomorebiNode) -> KomorebiNode | None:
        return as_node(workspace.get("monocle_container")) if isinstance(workspace, dict) else None

    def get_windows(self, container: KomorebiNode | None) -> list[KomorebiNode]:
        if not isinstance(container, dict):
            return []
        windows = as_node(container.get("windows"))
        if windows is None:
            return []
        elements = as_list(windows.get("elements"))
        if elements is None:
            return []
        return [add_index(window, i) for i, item in enumerate(elements) if (window := as_node(item)) is not None]

    def get_floating_windows(self, workspace: KomorebiNode) -> list[KomorebiNode]:
        if not isinstance(workspace, dict):
            return []
        floating = workspace.get("floating_windows")
        ring = as_node(floating)
        elements = as_list(ring.get("elements") if ring is not None else floating)
        if elements is None:
            return []
        return [add_index(window, i) for i, item in enumerate(elements) if (window := as_node(item)) is not None]
