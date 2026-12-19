import base64

from PyQt6.QtCore import QSize, Qt
from PyQt6.QtGui import QColor, QPainter, QPixmap
from PyQt6.QtQuick import QQuickImageProvider

from core.utils.icons.service import IconService
from core.utils.icons.sources import AppIcon, FileIcon, IconSource, ProcessIcon, StockIcon, WindowIcon

ICON_PROVIDER = "icon"


def window_icon_url(hwnd: int, revision: int) -> str:
    """The revision makes QML ask again once IconService has finished loading the icon."""
    return f"image://{ICON_PROVIDER}/window/{hwnd}/{revision}"


def icon_url(source: IconSource, revision: int) -> str:
    """The URL of any icon source. Paths and app ids are base64 so they survive as one URL segment."""
    match source:
        case WindowIcon(hwnd):
            return window_icon_url(hwnd, revision)
        case ProcessIcon(pid):
            kind, value = "process", str(pid)
        case AppIcon(aumid):
            kind, value = "app", base64.urlsafe_b64encode(aumid.encode()).decode()
        case FileIcon(path):
            kind, value = "file", base64.urlsafe_b64encode(path.encode()).decode()
        case StockIcon(stock):
            kind, value = "stock", str(stock)
    return f"image://{ICON_PROVIDER}/{kind}/{value}/{revision}"


def _source(kind: str, value: str) -> IconSource | None:
    try:
        match kind:
            case "window" if value.isdigit():
                return WindowIcon(int(value))
            case "process" if value.isdigit():
                return ProcessIcon(int(value))
            case "app":
                return AppIcon(base64.urlsafe_b64decode(value).decode())
            case "file":
                return FileIcon(base64.urlsafe_b64decode(value).decode())
            case "stock" if value.isdigit():
                return StockIcon(int(value))
            case _:
                return None
    except ValueError:
        return None


class IconImageProvider(QQuickImageProvider):
    def __init__(self) -> None:
        super().__init__(QQuickImageProvider.ImageType.Pixmap)

    def requestPixmap(self, id: str | None, requestedSize: QSize) -> tuple[QPixmap, QSize]:
        kind, _, rest = (id or "").partition("/")
        value, _, revision = rest.partition("/")
        _, _, tint = revision.partition("/tint/")
        source = _source(kind, value)
        size = requestedSize.width() if requestedSize.width() > 0 else 16
        pixmap = IconService.instance().get_icon(source, size, 1.0) if source is not None else None
        if pixmap is None:
            pixmap = QPixmap(size, size)
            pixmap.fill(Qt.GlobalColor.transparent)
        elif tint and not pixmap.isNull() and (color := QColor(f"#{tint}")).isValid():
            pixmap = pixmap.copy()
            painter = QPainter(pixmap)
            painter.setCompositionMode(QPainter.CompositionMode.CompositionMode_SourceIn)
            painter.fillRect(pixmap.rect(), color)
            painter.end()
        return pixmap, pixmap.size()
