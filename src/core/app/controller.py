import logging
import os
import sys
import threading
from typing import TYPE_CHECKING

from PyQt6.QtCore import QCoreApplication, QMetaObject, QProcess, Qt

from core.events.service import EventService

if TYPE_CHECKING:
    from core.cli.server import CliPipeHandler

_reload_lock = threading.Lock()
_cli_pipe_handler: CliPipeHandler | None = None


def reload_application(msg: str = "Reloading Application..."):
    if not _reload_lock.acquire(blocking=False):
        logging.warning("Reload already in progress, ignoring additional reload request.")
        return
    try:
        logging.info(msg)
        if _cli_pipe_handler is not None:
            _cli_pipe_handler.stop_cli_pipe_server()

        app = QCoreApplication.instance()
        if app is not None:
            QMetaObject.invokeMethod(app, "exit", Qt.ConnectionType.QueuedConnection)

        args = list(sys.argv)
        if "--restart-wait" not in args:
            args.append("--restart-wait")

        QProcess.startDetached(sys.executable, args)
    except Exception as e:
        logging.error("Error during reload: %s", e)
        os._exit(0)


def exit_application(msg: str = "Exiting Application..."):
    logging.info(msg)
    try:
        if _cli_pipe_handler is not None:
            _cli_pipe_handler.stop_cli_pipe_server()

        app = QCoreApplication.instance()
        if app is not None:
            QMetaObject.invokeMethod(app, "exit", Qt.ConnectionType.QueuedConnection)
    except:
        os._exit(0)


def process_cli_command(command: str):
    """
    Process CLI commands received from the Named Pipe server.
    Args:
        command (str): The command received from the CLI.
    """
    # Parse the command and options

    parts = command.strip().split()
    base_command = parts[0] if parts else ""

    # Extract screen parameter if present
    screen_name = None
    if "--screen" in command:
        screen_name = command.split("--screen", 1)[1].strip()
    elif "-s" in command:
        screen_name = command.split("-s", 1)[1].strip()

    if base_command == "reload":
        reload_application("Reloading Application from CLI...")

    elif base_command == "stop":
        exit_application("Exiting Application from CLI...")

    elif base_command in ["show-bar", "hide-bar", "toggle-bar"]:
        action = base_command.split("-")[0]
        EventService().emit_event("handle_bar_cli", action, screen_name)


def start_cli_server():
    from core.cli.server import CliPipeHandler

    handler = CliPipeHandler(process_cli_command)
    handler.start_cli_pipe_server()
    global _cli_pipe_handler
    _cli_pipe_handler = handler
