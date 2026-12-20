from PyQt6.QtCore import QEventLoop, QObject, QTimer
from PyQt6.QtQml import qmlRegisterSingletonType
from PyQt6.QtQuick import QQuickItem

from core.qml_types import QML_URI, QML_VERSION


def wait(ms: int) -> None:
    loop = QEventLoop()
    QTimer.singleShot(ms, loop.quit)
    loop.exec()


def renew_singleton(typ: type[QObject]) -> None:
    """Gives the next engine that uses the QML singleton its own one, where it would be null after an earlier test used
    it. PyQt allows 30 registrations in all, so only for tests of the singleton itself."""
    qmlRegisterSingletonType(typ, QML_URI, *QML_VERSION, lambda _engine, _script_engine: typ(), typ.__name__)


def find_item(parent: QQuickItem, name: str) -> QQuickItem | None:
    for child in parent.childItems():
        if child.objectName() == name:
            return child
        if (found := find_item(child, name)) is not None:
            return found
    return None
