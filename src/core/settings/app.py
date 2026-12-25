"""The Settings window's entry point."""

import logging
import os
import sys

from PyQt6 import sip
from PyQt6.QtCore import QUrl
from PyQt6.QtGui import QGuiApplication, QIcon, QWindow
from PyQt6.QtQml import QQmlComponent, QQmlEngine, qmlRegisterUncreatableType

from core.app.log import init_logger
from core.app.single_instance import single_instance_lock
from core.settings.config_editor import ConfigEditor
from core.utils.system import app_data_path
from core.utils.win32.dwm import enable_mica
from core.utils.win32.window_frame import extend_into_title_bar
from core.utils.win32.window_place import show_in_place
from env import load_env, set_defaults
from settings import APP_ICON, QML_IMPORT_PATH


def main() -> int:
    init_logger(path=str(app_data_path("settings/settings.log")), app="YASB Settings")
    load_env()
    set_defaults()
    app = QGuiApplication(sys.argv)
    app.setApplicationName("YASB Settings")
    app.setWindowIcon(QIcon(APP_ICON))

    qmlRegisterUncreatableType(ConfigEditor, "Yasb", 1, 0, "It is created by YASB Settings", "ConfigEditor")

    config = ConfigEditor()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    component = QQmlComponent(
        engine, QUrl.fromLocalFile(os.path.join(QML_IMPORT_PATH, "Yasb", "Settings", "SettingsWindow.qml"))
    )
    window = component.createWithInitialProperties({"config": config, "iconSource": QUrl.fromLocalFile(APP_ICON)})
    if not isinstance(window, QWindow):
        logging.error("Could not open YASB Settings: %s", [error.toString() for error in component.errors()])
        return 1
    window.setProperty("mica", enable_mica(int(window.winId())))
    extend_into_title_bar(window)
    show_in_place(window, "Settings")
    result = app.exec()
    # Deleted before Python shuts down
    sip.delete(window)
    sip.delete(engine)
    return result


if __name__ == "__main__":
    with single_instance_lock("yasb_settings"):
        sys.exit(main())
