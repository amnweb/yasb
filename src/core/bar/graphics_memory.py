import logging
import os

from PyQt6 import sip
from PyQt6.QtCore import QMetaObject, QObject, Qt, QTimer
from PyQt6.QtGui import QGuiApplication
from PyQt6.QtQml import QJSValue, qmlEngine
from PyQt6.QtQuick import QQuickItem, QQuickWindow

from core.bar.window import BarWindow
from core.utils.win32.bindings.kernel32 import GetCurrentThreadId
from core.utils.win32.bindings.user32 import SetWinEventHook, UnhookWinEvent
from core.utils.win32.constants import EVENT_OBJECT_SHOW, WINEVENT_OUTOFCONTEXT
from core.utils.win32.structs import WINEVENTPROC


class GraphicsMemory(QObject):
    """Frees the graphics memory of popups, tooltips and menus when they hide. The bars keep theirs."""

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._windows: dict[QQuickWindow, WindowMemory] = {}
        # Qt doesn't tell us when it opens a new window, but Windows does
        self._on_shown = WINEVENTPROC(self._window_shown)
        self._hook = SetWinEventHook(
            EVENT_OBJECT_SHOW,
            EVENT_OBJECT_SHOW,
            None,
            self._on_shown,
            os.getpid(),
            GetCurrentThreadId(),
            WINEVENT_OUTOFCONTEXT,
        )
        if not self._hook:
            logging.error("SetWinEventHook failed, hidden windows keep their graphics memory")

    def _window_shown(self, *_event: int | None) -> None:
        self.watch_windows()

    def watch_windows(self) -> None:
        self._windows = {window: memory for window, memory in self._windows.items() if not sip.isdeleted(window)}
        for window in QGuiApplication.allWindows():
            if isinstance(window, QQuickWindow) and not isinstance(window, BarWindow) and window not in self._windows:
                self._windows[window] = WindowMemory(window)

    def stop(self) -> None:
        if self._hook:
            UnhookWinEvent(self._hook)
            self._hook = 0
        self._windows.clear()


class WindowMemory(QObject):
    """Frees one window's graphics memory each time it hides."""

    def __init__(self, window: QQuickWindow) -> None:
        super().__init__()
        self._window = window
        self._released = False
        window.visibleChanged.connect(self._visible_changed)

    def _visible_changed(self, visible: bool) -> None:
        if not visible:
            # Not right away, YASB can hang if the window is still busy hiding
            QTimer.singleShot(0, self._release)
        else:
            if not sip.isdeleted(self._window):
                self._window.setPersistentGraphics(True)
                self._window.setPersistentSceneGraph(True)
            if self._released:
                self._released = False
                _redraw_shapes(self._window.contentItem())

    def _release(self) -> None:
        window = self._window
        if sip.isdeleted(window) or window.isVisible():
            return
        # Qt won't free anything while these are on. Queue releaseResources() so Qt invokes the
        # C++ slot from the event loop without Python holding the GIL while waiting on the render thread (#1322).
        window.setPersistentGraphics(False)
        window.setPersistentSceneGraph(False)
        QMetaObject.invokeMethod(window, "releaseResources", Qt.ConnectionType.QueuedConnection)
        self._released = True
        QTimer.singleShot(0, self._restore_persistence)

    def _restore_persistence(self) -> None:
        window = self._window
        if sip.isdeleted(window):
            return
        window.setPersistentGraphics(True)
        window.setPersistentSceneGraph(True)


def _redraw_shapes(item: QQuickItem | None) -> None:
    """Works around a bug in Qt 6.12, where shapes drawn with CurveRenderer are empty when a popup opens again.
    Switching the renderer and back brings them back."""
    if item is None:
        return
    for child in item.childItems():
        engine = qmlEngine(child)
        meta = child.metaObject()
        if child.inherits("QQuickShape") and engine is not None and meta is not None:
            # PyQt can't read or set this enum, but QML can
            renderers = meta.enumerator(meta.indexOfEnumerator("RendererType"))
            curve, _ = renderers.keyToValue("CurveRenderer")
            geometry, _ = renderers.keyToValue("GeometryRenderer")
            shape = engine.toScriptValue(child)
            if shape.property("preferredRendererType").toInt() == curve:
                shape.setProperty("preferredRendererType", QJSValue(geometry))
                shape.setProperty("preferredRendererType", QJSValue(curve))
        _redraw_shapes(child)
