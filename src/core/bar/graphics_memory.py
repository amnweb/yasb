from PyQt6 import sip
from PyQt6.QtCore import QObject, QTimer, pyqtProperty, pyqtSignal
from PyQt6.QtQml import QJSValue, qmlEngine
from PyQt6.QtQuick import QQuickItem, QQuickWindow


class GraphicsMemory(QObject):
    """Lets a window give back its graphics device, swapchain and scene graph each time it hides.

    They are given back after the window has hidden, so the window can be hidden any way, even inside a frame: giving
    them back while it hides there hangs the app.
    """

    windowChanged = pyqtSignal()

    def __init__(self, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._window: QQuickWindow | None = None
        self._released = False

    def _get_window(self) -> QQuickWindow | None:
        return self._window

    def _set_window(self, window: QQuickWindow | None) -> None:
        if window is self._window:
            return
        if self._window is not None and not sip.isdeleted(self._window):
            self._window.visibleChanged.disconnect(self._visible_changed)
        self._window = window
        self._released = False
        if window is not None:
            window.visibleChanged.connect(self._visible_changed)
        self.windowChanged.emit()

    window = pyqtProperty(QQuickWindow, _get_window, _set_window, notify=windowChanged)

    def _visible_changed(self, visible: bool) -> None:
        window = self._window
        if window is None:
            return
        if not visible:
            # Once the frame or handler that hid the window has returned
            QTimer.singleShot(0, self._release)
        elif self._released:
            self._released = False
            _redraw_shapes(window.contentItem())

    def _release(self) -> None:
        window = self._window
        if window is None or sip.isdeleted(window) or window.isVisible():
            return
        # Qt gives them back only from a window that doesn't keep them, so only for this call
        window.setPersistentGraphics(False)
        window.setPersistentSceneGraph(False)
        window.releaseResources()
        window.setPersistentGraphics(True)
        window.setPersistentSceneGraph(True)
        self._released = True


def _redraw_shapes(item: QQuickItem | None) -> None:
    """A workaround for a Qt bug, seen in Qt 6.12: CurveRenderer doesn't draw a Shape again after its scene graph is
    given back, until its path changes, so it would reopen empty. Switching it to another renderer and back makes it
    build its geometry again. Remove this once Qt fixes the bug."""
    if item is None:
        return
    for child in item.childItems():
        engine = qmlEngine(child)
        meta = child.metaObject()
        if child.inherits("QQuickShape") and engine is not None and meta is not None:
            # PyQt can't read or write the RendererType enum through QObject.property(), so through QML instead
            renderers = meta.enumerator(meta.indexOfEnumerator("RendererType"))
            curve, _ = renderers.keyToValue("CurveRenderer")
            geometry, _ = renderers.keyToValue("GeometryRenderer")
            shape = engine.toScriptValue(child)
            if shape.property("preferredRendererType").toInt() == curve:
                shape.setProperty("preferredRendererType", QJSValue(geometry))
                shape.setProperty("preferredRendererType", QJSValue(curve))
        _redraw_shapes(child)
