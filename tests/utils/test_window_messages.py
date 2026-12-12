# pyright: reportPrivateUsage=false

import ctypes

from PyQt6 import sip
from PyQt6.QtGui import QGuiApplication

from core.utils.win32 import window_messages
from core.utils.win32.constants import WM_FONTCHANGE
from core.utils.win32.structs import MSG
from core.utils.win32.window_messages import remove_window_message, window_message

OWN_MESSAGE = 0xC123
OTHER_MESSAGE = 0xC124
ANSWERED_MESSAGE = 0xC125


def send(message: int, wparam: int = 0, lparam: int = 0) -> bool:
    assert window_messages._filter is not None
    msg = MSG(77, message, wparam, lparam, 0, 0, 0)
    taken, _ = window_messages._filter.nativeEventFilter(b"windows_generic_MSG", sip.voidptr(ctypes.addressof(msg)))
    return taken


def test_a_message_reaches_only_its_own_handlers(qapp: QGuiApplication):
    received: list[tuple[int, int, int]] = []
    window_message(WM_FONTCHANGE, lambda hwnd, wparam, lparam: received.append((hwnd, wparam, lparam)))
    message_filter = window_messages._filter

    assert not send(WM_FONTCHANGE, 2**64 - 1, -5)
    assert not send(0x0010)
    assert received == [(77, 2**64 - 1, -5)]
    window_message(OTHER_MESSAGE, lambda hwnd, wparam, lparam: None)
    assert window_messages._filter is message_filter


def test_a_stopped_message_goes_no_further_than_its_handlers(qapp: QGuiApplication):
    received: list[tuple[int, int, int]] = []
    window_message(OWN_MESSAGE, lambda hwnd, wparam, lparam: received.append((hwnd, wparam, lparam)), stop=True)
    assert send(OWN_MESSAGE)
    assert received == [(77, 0, 0)]


def test_a_failing_or_removed_handler_leaves_the_others(qapp: QGuiApplication):
    received: list[str] = []

    def failing(*_: int) -> None:
        raise RuntimeError

    def removed(*_: int) -> None:
        received.append("removed")

    window_message(OTHER_MESSAGE, failing)
    window_message(OTHER_MESSAGE, removed)
    window_message(OTHER_MESSAGE, lambda hwnd, wparam, lparam: received.append("kept"))
    remove_window_message(OTHER_MESSAGE, removed)
    send(OTHER_MESSAGE)
    assert received == ["kept"]


def test_a_handler_that_returns_a_number_answers_the_message(qapp: QGuiApplication):
    window_message(ANSWERED_MESSAGE, lambda hwnd, wparam, lparam: 5)
    assert send(ANSWERED_MESSAGE)
