import logging
import os
import winreg
from contextlib import suppress

from PyQt6.QtGui import QFontDatabase, QGuiApplication
from PyQt6.QtQuick import QQuickWindow

from core.utils.win32.constants import WM_FONTCHANGE
from core.utils.win32.registry_keys import USER_FONTS_KEY
from core.utils.win32.window_messages import window_message


def start_font_loader() -> None:
    """Loads fonts installed while YASB runs."""
    known = _installed_fonts()

    def load_new(*_: int) -> None:
        nonlocal known
        fonts = _installed_fonts()
        loaded = False
        for path in fonts - known:
            if QFontDatabase.addApplicationFont(path) == -1:
                logging.warning("Could not load the installed font %s", path)
            else:
                loaded = True
        known = fonts
        if loaded:
            for window in QGuiApplication.topLevelWindows():
                if isinstance(window, QQuickWindow):
                    window.update()

    window_message(WM_FONTCHANGE, load_new)


def _installed_fonts() -> set[str]:
    """Installed font files, for this user and for all users."""
    folder = os.path.join(os.environ["WINDIR"], "Fonts")
    files: set[str] = set()
    for root in (winreg.HKEY_CURRENT_USER, winreg.HKEY_LOCAL_MACHINE):
        with suppress(OSError), winreg.OpenKey(root, USER_FONTS_KEY) as key:
            for i in range(winreg.QueryInfoKey(key)[1]):
                value = winreg.EnumValue(key, i)[1]
                if isinstance(value, str):
                    # All-users entries are file names, per-user ones full paths
                    files.add(os.path.join(folder, value))
    return files
