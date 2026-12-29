import copy
import faulthandler
import logging
import re
import warnings
from logging.handlers import RotatingFileHandler
from os.path import join

from PyQt6.QtCore import QMessageLogContext, QtMsgType, qInstallMessageHandler

from core.config import get_config_dir
from settings import APP_NAME, BUILD_VERSION, DEFAULT_LOG_FILENAME

LOG_PATH = join(get_config_dir(), DEFAULT_LOG_FILENAME)

LOG_FORMAT = "%(asctime)s,%(msecs)03d [%(levelname)s] [%(threadName)s] [%(name)s/%(filename)s:%(lineno)d]: %(message)s"
LOG_DATETIME = "%Y-%m-%d %H:%M:%S"
CONSOLE_FORMAT = "%(asctime)s,%(msecs)03d %(levelname)s: %(message)s"
CONSOLE_DATETIME = "%H:%M:%S"
CLI_LOG_FORMAT = "%(asctime)s,%(msecs)03d %(levelname)s: %(message)s"
CLI_LOG_DATETIME = "%H:%M:%S"


class Format:
    reset = "\033[0m"
    green = "\033[92m"
    yellow = "\033[93m"
    red = "\033[91m"
    red_bg = "\033[41m"
    underline = "\033[4m"
    gray = "\033[90m"
    blue = "\033[94m"


# ANSI escape codes for colors
LOG_COLORS = {
    "DEBUG": Format.blue,
    "INFO": Format.green,
    "WARNING": Format.yellow,
    "ERROR": Format.red,
    "CRITICAL": Format.red_bg,
    "RESET": Format.reset,
}


class ColoredFormatter(logging.Formatter):
    def format(self, record: logging.LogRecord) -> str:
        # The handlers after this one get the same record
        record = copy.copy(record)
        log_color = LOG_COLORS.get(record.levelname, LOG_COLORS["RESET"])
        record.levelname = f"{log_color}{record.levelname:>8}{LOG_COLORS['RESET']}"
        return super().format(record)


class _LogFile(RotatingFileHandler):
    def doRollover(self) -> None:
        super().doRollover()
        if self.stream is not None:
            faulthandler.enable(file=self.stream, all_threads=True, c_stack=False)


def _suppress_third_party_warnings():
    """Suppress noisy warnings and logs from third-party libraries."""
    logging.getLogger("asyncio").setLevel(logging.WARNING)
    logging.getLogger("PIL").setLevel(logging.INFO)
    logging.getLogger("comtypes").setLevel(logging.ERROR)
    warnings.filterwarnings("ignore", category=UserWarning, module="pycaw")


# Suppress Qt internal messages (e.g. QObject::disconnect wildcard warnings from QWebSocket)
_QT_SUPPRESSED_PREFIXES = (
    "QObject::disconnect",
    "Could not create pixmap from",
    "Retrying to obtain clipboard",
    "QEventDispatcherWin32Private::registerTimer: Failed to create a precise timer",
)
_QT_LEVELS = {
    QtMsgType.QtDebugMsg: logging.DEBUG,
    QtMsgType.QtInfoMsg: logging.INFO,
    QtMsgType.QtWarningMsg: logging.WARNING,
    QtMsgType.QtCriticalMsg: logging.ERROR,
    QtMsgType.QtFatalMsg: logging.CRITICAL,
}
# Hot reload loads each QML file under a URL with its revision
_QML_REVISION = re.compile(r"\?revision=\d+")
_qt_logger = logging.getLogger("qt")


def _qt_message_handler(msg_type: QtMsgType, _context: QMessageLogContext, message: str | None) -> None:
    if not message or message.startswith(_QT_SUPPRESSED_PREFIXES):
        return
    _qt_logger.log(_QT_LEVELS.get(msg_type, logging.WARNING), _QML_REVISION.sub("", message))


def _install_qt_message_filter():
    qInstallMessageHandler(_qt_message_handler)


def init_logger(path: str = LOG_PATH, app: str = APP_NAME):
    _suppress_third_party_warnings()
    _install_qt_message_filter()
    # File handler should be without colors
    file_handler = _LogFile(path, maxBytes=1024 * 1024, backupCount=5, encoding="utf-8")
    file_handler.setLevel(logging.DEBUG)
    file_handler.setFormatter(logging.Formatter(LOG_FORMAT, datefmt=LOG_DATETIME))
    # Configure logging with colors
    console_handler = logging.StreamHandler()
    console_handler.setLevel(logging.DEBUG)
    console_handler.setFormatter(ColoredFormatter(CONSOLE_FORMAT, datefmt=CONSOLE_DATETIME))
    handlers: list[logging.Handler] = [file_handler, console_handler]
    logging.basicConfig(level=logging.DEBUG, handlers=handlers)
    # c_stack is dead on Windows
    if file_handler.stream is not None:
        faulthandler.enable(file=file_handler.stream, all_threads=True, c_stack=False)
    logging.info("%s v%s", app, BUILD_VERSION)
