"""The hourly check for addon updates."""

import json
import logging
import os
import threading
import time
import zipfile
from typing import Any, cast

from PyQt6.QtCore import QObject, QTimer, pyqtSignal

from core.addons import operations
from core.addons import settings as addon_settings
from core.app.windows.toast import ToastNotifier, on_toast
from core.utils.shell_utils import shell_open
from core.utils.system import app_data_path
from settings import APP_ICON_TRANSPARENT, SCRIPT_PATH

ADDONS_EXE_PATH = os.path.join(SCRIPT_PATH, "yasb_addons.exe")
ADDONS_TOAST_ACTION = "addons"
STATE_FILE = "addons/update_check.json"
FIRST_CHECK_MS = 60 * 1000
CHECK_EVERY_MS = 60 * 60 * 1000
# Seconds between checks, kept across restarts
LEAST_BETWEEN = 55 * 60

# id, name, new version
type Update = tuple[str, str, int]


def find_updates() -> list[Update]:
    """Installed widgets and addons with a newer version."""
    operations.forget_index()
    installed = operations.installed()
    # Fails the whole check when the index can't be read
    if installed:
        operations.addons_index()
    found: list[Update] = []
    for addon_id, _kind, folder in installed:
        data = operations.read_manifest(folder)
        if data is None:
            continue
        try:
            newer = operations.newer(folder, data)
        except (OSError, ValueError, KeyError, zipfile.BadZipFile) as e:
            logging.info("Could not check %s for an update: %s", addon_id, e)
            continue
        if isinstance(newer, int):
            found.append((addon_id, operations.title(folder, data), newer))
    return found


def message(updates: list[Update]) -> tuple[str, str]:
    """The notification's title and text."""
    names = [name for _, name, _ in updates]
    if len(names) == 1:
        return "Addon update available", f"Version {updates[0][2]} of {names[0]} is ready to install."
    # "a, b and 3 more" or "a, b and c"
    shown, rest = (names[:2], f"{len(names) - 2} more") if len(names) > 3 else (names[:-1], names[-1])
    return f"{len(names)} addon updates available", f"{', '.join(shown)} and {rest} have updates ready to install."


def _read_state() -> dict[str, Any]:
    """The last check time and the versions already notified."""
    try:
        data = json.loads(app_data_path(STATE_FILE).read_bytes())
    except OSError, ValueError:
        return {}
    return cast(dict[str, Any], data) if isinstance(data, dict) else {}


def _write_state(state: dict[str, Any]) -> None:
    try:
        app_data_path(STATE_FILE).write_text(json.dumps(state), encoding="utf-8")
    except OSError as e:
        logging.warning("Could not save %s: %s", STATE_FILE, e)


def _open_installed_addons() -> None:
    if os.path.exists(ADDONS_EXE_PATH):
        shell_open(ADDONS_EXE_PATH, parameters="--installed")
    else:
        logging.warning("YASB Addons is not at %s", ADDONS_EXE_PATH)


class AddonUpdateChecker(QObject):
    """Checks on a thread, and shows the notification on the main thread."""

    _found = pyqtSignal(object)

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._checking = False
        self._found.connect(self._tell)
        on_toast(ADDONS_TOAST_ACTION, _open_installed_addons)
        self._timer = QTimer(self)
        self._timer.setInterval(CHECK_EVERY_MS)
        self._timer.timeout.connect(self.check)
        self._timer.start()
        QTimer.singleShot(FIRST_CHECK_MS, self.check)

    def check(self) -> None:
        if self._checking or not addon_settings.load().check_updates:
            return
        checked = _read_state().get("checked")
        if isinstance(checked, (int, float)) and time.time() - checked < LEAST_BETWEEN:
            return
        self._checking = True
        threading.Thread(target=self._run, daemon=True, name="AddonUpdateCheck").start()

    def _run(self) -> None:
        try:
            updates = find_updates()
        except (OSError, ValueError, KeyError, TypeError) as e:
            logging.info("Could not check for addon updates: %s", e)
            updates = None
        except Exception:
            logging.exception("The addon update check failed")
            updates = None
        try:
            self._found.emit(updates)
        except RuntimeError:
            # YASB exited first
            pass

    def _tell(self, updates: list[Update] | None) -> None:
        """Shows the notification for updates not notified yet."""
        self._checking = False
        if updates is None:
            return
        told = _read_state().get("told")
        told = cast(dict[str, Any], told) if isinstance(told, dict) else {}
        new = [update for update in updates if told.get(update[0]) != update[2]]
        _write_state({"checked": time.time(), "told": {addon_id: version for addon_id, _, version in updates}})
        if not new:
            return
        title, text = message(updates)
        try:
            ToastNotifier().show(
                icon_path=APP_ICON_TRANSPARENT,
                title=title,
                message=text,
                launch_label="View updates",
                action=ADDONS_TOAST_ACTION,
            )
        except Exception:
            logging.exception("Could not show the addon update notification")
