import ctypes
import logging
from collections.abc import Callable
from typing import Any, override

from PyQt6 import sip
from PyQt6.QtCore import QAbstractNativeEventFilter, QCoreApplication

from core.utils.win32.structs import MSG

# hwnd, wParam, lParam
type MessageHandler = Callable[[int, int, int], int | None]


class _MessageFilter(QAbstractNativeEventFilter):
    def __init__(self) -> None:
        super().__init__()
        self.handlers: dict[int, list[MessageHandler]] = {}
        self.stopped: set[int] = set()

    @override
    def nativeEventFilter(self, eventType: Any, message: sip.voidptr | None) -> tuple[bool, sip.voidptr]:
        if eventType == b"windows_generic_MSG" and message is not None:
            msg = ctypes.cast(int(message), ctypes.POINTER(MSG)).contents
            if handlers := self.handlers.get(msg.message):
                hwnd, wparam, lparam = int(msg.hwnd or 0), int(msg.wParam or 0), int(msg.lParam or 0)
                for handler in tuple(handlers):
                    try:
                        if (result := handler(hwnd, wparam, lparam)) is not None:
                            return True, sip.voidptr(result)
                    except Exception:
                        logging.exception("A handler of window message %#x failed", msg.message)
                return msg.message in self.stopped, sip.voidptr(0)
        return False, sip.voidptr(0)


_filter: _MessageFilter | None = None


def window_message(message: int, handler: MessageHandler, stop: bool = False) -> None:
    """Calls handler for each `message` YASB's windows get. This is YASB's only native event filter, so add handlers
    here instead of installing another one. A handler that returns a number answers the message with it.

    Qt runs native filters twice for a posted message, once in its event loop and once in the window procedure, so
    the handler gets it twice. stop drops the message after the first time. Use it only for a message Qt itself does
    not need, like the shell hook's."""
    global _filter
    if _filter is None:
        _filter = _MessageFilter()
        app = QCoreApplication.instance()
        if app is not None:
            app.installNativeEventFilter(_filter)
    _filter.handlers.setdefault(message, []).append(handler)
    if stop:
        _filter.stopped.add(message)


def remove_window_message(message: int, handler: MessageHandler) -> None:
    """Stops calling handler for `message`."""
    if _filter is not None and handler in (handlers := _filter.handlers.get(message, [])):
        handlers.remove(handler)
