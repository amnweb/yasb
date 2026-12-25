# pyright: reportPrivateUsage=false

import re
import subprocess
import sys
from collections.abc import Iterator
from ctypes.wintypes import RECT
from datetime import timedelta
from pathlib import Path
from typing import Any
from unittest.mock import Mock

import pytest
from PyQt6 import sip
from PyQt6.QtCore import QEvent, QMetaObject, QObject, QSize, Qt, QUrl, pyqtSignal
from PyQt6.QtGui import QColor, QGuiApplication, QImage, QImageIOHandler, QImageWriter, QKeyEvent
from PyQt6.QtQml import QQmlComponent, QQmlEngine, QQmlError, QQmlProperty
from PyQt6.QtQuick import QQuickItem, QQuickWindow
from winrt.windows.ui.composition import CompositionBrush, CompositionMaskBrush, ContainerVisual, SpriteVisual, Visual

from core.qml_types import register_qml_types
from core.services.wallpapers import engine as wallpaper_engine
from core.services.wallpapers import images, manager, thumbnails
from core.services.wallpapers.engine import WallpaperEngine, _ImageLoader
from core.services.wallpapers.library import WallpaperLibrary
from core.services.wallpapers.manager import WallpaperManager
from core.services.wallpapers.thumbnails import WallpaperThumbnail, thumbnail_file
from core.services.wallpapers.transitions import TRANSITIONS, Scene
from core.utils.win32.composition import compositor, drawing_surface
from core.widget_files import BUILTIN_WIDGETS_DIR
from settings import QML_IMPORT_PATH
from tests.support.bar import create_with_bar
from tests.support.qt import find_item, wait


def until(condition: Any) -> None:
    for _ in range(200):
        if condition():
            return
        wait(10)
    assert condition()


@pytest.fixture
def folder(tmp_path: Path, qapp: QGuiApplication) -> Path:
    """Wallpapers named so File Explorer's order differs from a plain sort."""
    for number, colour in ((1, "#ff0000"), (2, "#00ff00"), (10, "#0000ff")):
        image = QImage(160, 90, QImage.Format.Format_RGB32)
        image.fill(QColor(colour))
        image.save(str(tmp_path / f"wallpaper {number}.png"))
    return tmp_path


SCREENS = [(1920, 0, 3840, 1080), (0, 0, 1920, 1080)]


class FakeDesktop:
    def __init__(self, shown: str) -> None:
        self.set: list[tuple[str | None, str]] = []
        # What Windows shows on every screen
        self.shown = shown
        self.own: dict[str | None, str] = {}
        self.failing = False

    def GetMonitorDevicePathCount(self) -> int:
        return 2

    def GetMonitorDevicePathAt(self, index: int) -> str:
        return f"monitor-{index}"

    def GetMonitorRECT(self, monitor: str) -> RECT:
        return RECT(*SCREENS[int(monitor[-1])])

    def GetWallpaper(self, monitor: str | None) -> str:
        return self.own.get(monitor, self.shown)

    def SetWallpaper(self, monitor: str | None, path: str) -> None:
        if self.failing:
            raise OSError("SetWallpaper failed")
        self.set.append((monitor, Path(path).name))
        if monitor is None:
            self.shown = path


class FakeEngine(QObject):
    finished = pyqtSignal(str)
    wallpaperSet = pyqtSignal(str)
    closed = pyqtSignal()
    made: list[FakeEngine] = []

    def __init__(
        self,
        image_path: str,
        transition: str,
        duration_ms: int,
        shown_path: str,
        screen: tuple[int, int, int, int] | None = None,
        own_wallpapers: dict[tuple[int, int, int, int], str] | None = None,
    ):
        super().__init__()
        self.image_path = image_path
        self.transition = transition
        self.duration_ms = duration_ms
        self.shown_path = shown_path
        self.screen = screen
        self.own_wallpapers = own_wallpapers
        self.on_desktop = True
        self.playing = True
        FakeEngine.made.append(self)

    def start(self) -> None:
        pass

    def finish(self) -> None:
        self.playing = False
        self.finished.emit(self.image_path)

    def close(self) -> None:
        """As when Windows destroys the window, putting the wallpaper up."""
        self.on_desktop = False
        self.closed.emit()


@pytest.fixture
def desktop(monkeypatch: pytest.MonkeyPatch, folder: Path) -> FakeDesktop:
    desktop = FakeDesktop(str(folder / "wallpaper 2.png"))
    FakeEngine.made = []
    monkeypatch.setattr(manager, "_desktop_wallpaper", lambda: desktop)
    monkeypatch.setattr(manager, "WallpaperEngine", FakeEngine)
    monkeypatch.setattr(WallpaperManager, "_engine", None)
    monkeypatch.setattr(WallpaperLibrary, "_last_random", None)

    def current_wallpapers(screens: dict[str, tuple[int, int, int, int]]) -> dict[str, str]:
        return dict.fromkeys(screens, desktop.shown)

    monkeypatch.setattr(images, "current_wallpapers", current_wallpapers)
    return desktop


def test_a_thumbnail_covers_the_size_and_is_cached(folder: Path):
    path = thumbnail_file(str(folder / "wallpaper 1.png"), 40, 40)
    image = QImage(path)
    assert (image.width(), image.height()) == (40, 40)
    assert image.pixelColor(20, 20) == QColor("#ff0000")
    assert thumbnails.cached_file(str(folder / "wallpaper 1.png"), 40, 40) == path
    assert thumbnail_file(str(folder / "missing.png"), 40, 40) == ""


def test_a_thumbnail_another_thread_made_is_not_replaced():
    image = QImage(4, 4, QImage.Format.Format_RGB32)
    for colour in ("#ff0000", "#0000ff"):
        image.fill(QColor(colour))
        thumbnails.save("twice.png", image)
    assert QImage(str(thumbnails.FOLDER / "twice.png")).pixelColor(0, 0) == QColor("#ff0000")
    assert not list(thumbnails.FOLDER.glob("twice.png.*"))


def test_a_thumbnail_object_gives_qml_a_file_once_it_is_made(folder: Path):
    made = WallpaperThumbnail()
    made.setProperty("path", str(folder / "wallpaper 10.png"))
    made.setProperty("size", QSize(32, 18))
    until(lambda: not made.property("source").isEmpty())
    image = QImage(made.property("source").toLocalFile())
    assert (image.width(), image.height()) == (32, 18)


def test_the_library_lists_wallpapers_and_finds_the_one_set(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    library.setProperty("folders", [str(folder)])
    library.refresh()
    until(lambda: not library.property("scanning"))
    assert [image["name"] for image in library.property("images")] == ["wallpaper 1", "wallpaper 2", "wallpaper 10"]
    screen = QGuiApplication.primaryScreen()
    assert screen is not None
    assert library.currentIndex(screen.name()) == 1
    assert library.currentIndex("elsewhere") == -1


def test_destroying_the_library_does_not_wait_for_thumbnail_pruning(tmp_path: Path):
    # A subprocess keeps an accidental wait in Qt's destructor from hanging the suite.
    script = """
import sys
from threading import Event

from PyQt6 import sip
from PyQt6.QtGui import QGuiApplication

from core.services.wallpapers import thumbnails
from core.services.wallpapers.library import WallpaperLibrary

app = QGuiApplication([])
pruning = Event()
release = Event()
finished = Event()

def prune():
    pruning.set()
    release.wait()
    finished.set()

thumbnails.prune = prune
library = WallpaperLibrary()
library.setProperty("folders", [sys.argv[1]])
library.refresh()
try:
    assert pruning.wait(5), "the scan did not start pruning"
    sip.delete(library)
finally:
    release.set()
assert finished.wait(5), "pruning did not finish"
"""
    result = subprocess.run(
        [sys.executable, "-c", script, str(tmp_path)],
        cwd=Path(__file__).resolve().parents[2] / "src",
        capture_output=True,
        text=True,
        timeout=15,
        check=False,
    )
    assert result.returncode == 0, result.stderr


def test_setting_a_wallpaper_plays_the_transition_first(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    path = str(folder / "wallpaper 1.png")
    library.setWallpaper(path)
    assert desktop.set == [(None, "wallpaper 1.png")]

    library.setProperty("transition", "circle")
    library.setWallpaper(path)
    [engine] = FakeEngine.made
    # From the wallpaper Windows was given
    assert engine.transition == "circle" and engine.shown_path == desktop.shown and len(desktop.set) == 1
    engine.finish()
    assert desktop.set[-1] == (None, "wallpaper 1.png") and engine.screen is engine.own_wallpapers is None


def test_screens_with_different_wallpapers_each_start_from_their_own(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    library.setProperty("transition", "circle")
    desktop.own = {
        None: "",
        "monitor-0": str(folder / "wallpaper 2.png"),
        "monitor-1": str(folder / "wallpaper 10.png"),
    }
    library.setWallpaper(str(folder / "wallpaper 1.png"))
    [engine] = FakeEngine.made
    assert engine.own_wallpapers == {SCREENS[0]: desktop.own["monitor-0"], SCREENS[1]: desktop.own["monitor-1"]}


@pytest.mark.parametrize(
    ("fit", "right", "old"),
    [
        ("fill", "wallpaper 2.png", ["#00ff00", "#0000ff"]),
        ("fill", "deleted.png", []),
        ("span", "wallpaper 2.png", ["#ff0000", "#ff0000"]),
    ],
)
def test_the_engine_reads_the_wallpaper_of_each_screen(
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch, folder: Path, fit: str, right: str, old: list[str]
):
    areas = [(1920, 0, 1920, 1080, 1.0), (0, 0, 1920, 1080, 1.0)]
    transcoded = Mock(return_value=str(folder / "wallpaper 1.png"))
    monkeypatch.setattr(wallpaper_engine, "_attach_to_workerw", Mock(return_value=areas))
    monkeypatch.setattr(wallpaper_engine, "_enum_physical_monitors", Mock(return_value=SCREENS))
    monkeypatch.setattr(wallpaper_engine, "_read_fit_mode", Mock(return_value=fit))
    monkeypatch.setattr(wallpaper_engine, "_transcoded_wallpaper_path", transcoded)
    show = Mock()
    monkeypatch.setattr(WallpaperEngine, "_show", show)
    own = {SCREENS[1]: str(folder / "wallpaper 10.png"), SCREENS[0]: str(folder / right)}
    engine = WallpaperEngine(str(folder / "wallpaper 1.png"), "circle", 1, "", None, own)
    finished: list[str] = []
    engine.finished.connect(finished.append)
    engine.start()
    until(lambda: finished)
    shown: list[QImage] = show.call_args.args[0] if show.called else []
    assert [image.pixelColor(960, 540).name() for image in shown] == old
    engine.close()


def test_one_screen_whose_old_wallpaper_is_gone_has_no_transition(
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch, folder: Path
):
    monkeypatch.setattr(wallpaper_engine, "_attach_to_workerw", Mock(return_value=[(0, 0, 1920, 1080, 1.0)]))
    monkeypatch.setattr(wallpaper_engine, "_enum_physical_monitors", Mock(return_value=[SCREENS[1]]))
    monkeypatch.setattr(wallpaper_engine, "_read_fit_mode", Mock(return_value="fill"))
    show = Mock()
    monkeypatch.setattr(WallpaperEngine, "_show", show)
    path = str(folder / "wallpaper 1.png")
    engine = WallpaperEngine(path, "circle", 1, str(folder / "deleted.png"), SCREENS[1])
    finished: list[str] = []
    engine.finished.connect(finished.append)
    engine.start()
    until(lambda: finished)
    assert finished == [path] and not show.called


def test_a_wallpaper_for_one_screen_plays_the_transition_there(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    library.setProperty("transition", "circle")
    path = str(folder / "wallpaper 1.png")
    desktop.own["monitor-1"] = str(folder / "wallpaper 10.png")
    assert library.screenCount() == 2 and not library.setWallpaperOn(path, 2)
    assert library.setWallpaperOn(path, 1)
    [engine] = FakeEngine.made
    assert (engine.screen, engine.shown_path) == (SCREENS[1], desktop.own["monitor-1"]) and desktop.set == []
    engine.finish()
    assert desktop.set == [("monitor-1", "wallpaper 1.png")]


@pytest.mark.parametrize(
    ("fit", "screen", "played"),
    [
        ("fill", None, [0, 1]),
        ("fill", 0, [0]),
        ("fill", 1, [1]),
        ("span", None, [0, 1]),
        ("span", 1, []),
        ("tile", 1, []),
    ],
)
def test_the_engine_plays_only_on_the_screen_asked_for(
    qapp: QGuiApplication, monkeypatch: pytest.MonkeyPatch, fit: str, screen: int | None, played: list[int]
):
    areas = [(1920, 0, 1920, 1080, 1.0), (0, 0, 1920, 1080, 1.0)]
    loader = Mock()
    monkeypatch.setattr(wallpaper_engine, "_attach_to_workerw", Mock(return_value=areas))
    monkeypatch.setattr(wallpaper_engine, "_enum_physical_monitors", Mock(return_value=SCREENS))
    monkeypatch.setattr(wallpaper_engine, "_read_fit_mode", Mock(return_value=fit))
    monkeypatch.setattr(wallpaper_engine, "_ImageLoader", loader)
    engine = WallpaperEngine("new.png", "circle", 800, "old.png", None if screen is None else SCREENS[screen])
    finished: list[str] = []
    engine.finished.connect(finished.append)
    engine.start()
    if played:
        assert loader.call_args.args[2] == [areas[index] for index in played] and finished == []
    else:
        assert not loader.called and finished == ["new.png"]
    engine.close()


def test_the_transition_plays_as_long_as_asked_and_not_at_all_for_zero(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    path = str(folder / "wallpaper 1.png")
    library.setProperty("transition", "circle")
    library.setWallpaper(path)
    library.setProperty("transitionDuration", 1500)
    FakeEngine.made[0].finish()
    FakeEngine.made[0].close()
    library.setWallpaper(path)
    assert [engine.duration_ms for engine in FakeEngine.made] == [800, 1500]
    FakeEngine.made[1].finish()
    FakeEngine.made[1].close()

    library.setProperty("transitionDuration", 0)
    assert library.setWallpaper(str(folder / "wallpaper 10.png"))
    assert len(FakeEngine.made) == 2 and desktop.set[-1] == (None, "wallpaper 10.png")


def test_no_wallpaper_is_set_while_a_transition_plays(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    library.setProperty("transition", "circle")
    library.setWallpaper(str(folder / "wallpaper 1.png"))
    [engine] = FakeEngine.made
    assert not library.setWallpaper(str(folder / "wallpaper 10.png"))
    assert not library.setWallpaperOn(str(folder / "wallpaper 2.png"), 1)
    assert len(FakeEngine.made) == 1 and desktop.set == []
    engine.finish()
    assert not WallpaperManager.transition_playing()
    # The next one takes the finished transition off the desktop
    assert library.setWallpaper(str(folder / "wallpaper 10.png"))
    assert not engine.on_desktop and FakeEngine.made[-1].image_path == str(folder / "wallpaper 10.png")


def test_a_transition_whose_wallpaper_windows_refuses_closes_itself(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    library.setProperty("transition", "circle")
    announced: list[str] = []
    library.wallpaperSet.connect(announced.append)
    desktop.failing = True
    library.setWallpaper(str(folder / "wallpaper 1.png"))
    [engine] = FakeEngine.made
    engine.finish()
    # Windows would never destroy it
    assert not engine.on_desktop and not WallpaperManager.transition_playing()
    # Nor is a wallpaper Windows did not take announced, with or without a transition
    library.setProperty("transition", "")
    library.setWallpaperOn(str(folder / "wallpaper 2.png"), 1)
    assert announced == []


def test_a_wallpaper_is_announced_once_windows_has_it(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    library.setProperty("transition", "circle")
    announced: list[tuple[str, str]] = []

    def announce(path: str) -> None:
        # With the wallpaper Windows shows by then
        announced.append((path, desktop.shown))

    library.wallpaperSet.connect(announce)
    first, second = str(folder / "wallpaper 1.png"), str(folder / "wallpaper 10.png")
    library.setWallpaper(first)
    # Not set, so never announced
    library.setWallpaper(second)
    assert announced == []
    [engine] = FakeEngine.made
    engine.finish()
    assert announced == [(first, first)]
    engine.close()
    library.setWallpaperOn(second, 1)
    FakeEngine.made[-1].finish()
    assert announced[-1][0] == second


def test_an_image_becomes_a_surface_of_the_shared_compositor(qapp: QGuiApplication):
    # Through Direct3D and the composition interop, which a PyWinRT update could break
    image = QImage(64, 32, QImage.Format.Format_RGB32)
    image.fill(QColor("#336699"))
    surface = drawing_surface(image)
    assert (surface.size.width, surface.size.height) == (64, 32)


@pytest.mark.parametrize("name", TRANSITIONS)
def test_every_transition_brings_the_new_wallpaper_in_front_of_the_old(qapp: QGuiApplication, name: str):
    shared = compositor()
    monitor = shared.create_container_visual()
    old = shared.create_sprite_visual()
    old.brush = shared.create_surface_brush(drawing_surface(QImage(64, 32, QImage.Format.Format_RGB32)))
    monitor.children.insert_at_top(old)
    new = shared.create_surface_brush(drawing_surface(QImage(64, 32, QImage.Format.Format_RGB32)))
    TRANSITIONS[name](Scene(shared, monitor, old, new, 64, 32, timedelta(milliseconds=800)))
    first, *above = monitor.children
    assert first == old and any(brush == new for visual in above for brush in brushes(visual))


def brushes(visual: Visual) -> Iterator[CompositionBrush]:
    try:
        brush = visual.as_(SpriteVisual).brush
        yield brush
        yield brush.as_(CompositionMaskBrush).source
    except OSError:
        pass
    for child in visual.as_(ContainerVisual).children:
        yield from brushes(child)


def test_the_docs_list_every_transition():
    docs = (Path(__file__).parents[2] / "docs" / "services" / "(Service)-Wallpapers.md").read_text(encoding="utf-8")
    section = docs.split("#### transition : string", 1)[1].split("Default:", 1)[0]
    assert set(re.findall(r"`(\w+)`", section)) == set(TRANSITIONS)


def test_the_transition_turns_both_wallpapers_as_their_exif_orientation_asks(tmp_path: Path):
    path = str(tmp_path / "turned.jpg")
    writer = QImageWriter(path)
    writer.setTransformation(QImageIOHandler.Transformation.TransformationRotate90)
    assert writer.write(QImage(40, 20, QImage.Format.Format_RGB32))
    assert _ImageLoader._read(path).size() == QSize(20, 40)


def test_a_random_pick_refused_while_a_transition_is_up_is_not_remembered(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    library.setProperty("folders", [str(folder)])
    library.setProperty("transition", "circle")
    library.refresh()
    until(lambda: not library.property("scanning"))
    library.setWallpaper(str(folder / "wallpaper 1.png"))
    library._set_random()
    assert len(FakeEngine.made) == 1 and WallpaperLibrary._last_random is None


def test_a_random_wallpaper_is_never_the_last_random_one(desktop: FakeDesktop, folder: Path):
    library = WallpaperLibrary()
    library.setProperty("folders", [str(folder)])
    picks: list[str] = []
    for _ in range(6):
        library.setRandomWallpaper()
        until(lambda: len(desktop.set) > len(picks))
        picks.append(desktop.set[-1][1])
    assert all(first != second for first, second in zip(picks, picks[1:], strict=False))


def load_widget(folder: Path) -> tuple[QQuickItem, QQuickWindow, QQmlEngine, list[str]]:
    register_qml_types()
    engine = QQmlEngine()
    engine.addImportPath(QML_IMPORT_PATH)
    warnings: list[str] = []

    def collect(errors: list[QQmlError]) -> None:
        warnings.extend(error.toString() for error in errors)

    engine.warnings.connect(collect)
    component = QQmlComponent(engine, QUrl.fromLocalFile(str(BUILTIN_WIDGETS_DIR / "Wallpapers" / "Wallpapers.qml")))
    widget = create_with_bar(component)
    assert isinstance(widget, QQuickItem), [error.toString() for error in component.errors()]
    settings = widget.property("settings")
    settings.setProperty("folders", [str(folder)])
    settings.setProperty("animationDuration", 10)
    host = QQuickWindow()
    widget.setParentItem(host.contentItem())
    return widget, host, engine, warnings


def open_gallery(widget: QQuickItem) -> QQuickWindow:
    QMetaObject.invokeMethod(widget, "toggleGallery")
    window = QQmlProperty.read(widget, "opened")
    assert isinstance(window, QQuickWindow)
    until(lambda: QQmlProperty.read(gallery_list(window), "count") == 3 and window.property("sliding"))
    return window


def gallery_list(window: QQuickWindow) -> QQuickItem:
    view = find_item(window.contentItem(), "wallpapers")  # type: ignore[arg-type]
    assert view is not None
    return view


def press(window: QQuickWindow, key: Qt.Key, held: bool = False) -> None:
    event = QKeyEvent(QEvent.Type.KeyPress, key, Qt.KeyboardModifier.NoModifier, "", held)
    QGuiApplication.sendEvent(window, event)


def centred(view: QQuickItem) -> int:
    """The index of the thumbnail drawn largest, the one in the centre."""
    cards = [item for item in view.childItems() if item.property("growth") is not None]
    return max(cards, key=lambda item: item.property("growth")).property("index")


def test_the_gallery_opens_on_the_wallpaper_set_and_enter_sets_the_selected_one(desktop: FakeDesktop, folder: Path):
    widget, host, _engine, warnings = load_widget(folder)
    window = open_gallery(widget)
    view = gallery_list(window)
    assert QQmlProperty.read(view, "selected") == 1
    press(window, Qt.Key.Key_End)
    assert QQmlProperty.read(view, "selected") == 2
    # A carousel: the first wallpaper follows the last
    press(window, Qt.Key.Key_Right)
    assert QQmlProperty.read(view, "selected") == 0
    press(window, Qt.Key.Key_Left)
    assert QQmlProperty.read(view, "selected") == 2
    press(window, Qt.Key.Key_Return)
    assert desktop.set == [(None, "wallpaper 10.png")]
    until(lambda: QQmlProperty.read(widget, "opened") is None)
    assert not warnings
    sip.delete(widget)
    sip.delete(host)


def test_a_held_key_slides_at_a_steady_speed_and_stops_where_it_is_let_go(desktop: FakeDesktop, folder: Path):
    widget, host, _engine, warnings = load_widget(folder)
    window = open_gallery(widget)
    view = gallery_list(window)
    until(lambda: centred(view) == 1)
    press(window, Qt.Key.Key_Right)
    # Repeats of a held key wait for the carousel to catch up instead of piling up ahead of it
    for _ in range(5):
        press(window, Qt.Key.Key_Right, held=True)
    assert QQmlProperty.read(view, "target") == 2
    until(lambda: abs(QQmlProperty.read(view, "position") - 2) < 0.01)
    assert centred(view) == 2 and QQmlProperty.read(view, "selected") == 2
    assert not warnings
    sip.delete(widget)
    sip.delete(host)


def test_a_held_page_key_pages_once_per_slide_and_stops_where_it_is_let_go(desktop: FakeDesktop, folder: Path):
    widget, host, _engine, warnings = load_widget(folder)
    window = open_gallery(widget)
    view = gallery_list(window)
    start, page = QQmlProperty.read(view, "target"), QQmlProperty.read(view, "page")
    press(window, Qt.Key.Key_PageDown)
    for _ in range(20):
        press(window, Qt.Key.Key_PageDown, held=True)
    assert QQmlProperty.read(view, "target") == start + page
    until(lambda: abs(QQmlProperty.read(view, "position") - (start + page)) < 0.01)
    press(window, Qt.Key.Key_PageUp)
    assert QQmlProperty.read(view, "target") == start
    assert not warnings
    sip.delete(widget)
    sip.delete(host)


def test_escape_closes_the_gallery_without_setting_anything(desktop: FakeDesktop, folder: Path):
    widget, host, engine, _warnings = load_widget(folder)
    window = open_gallery(widget)
    # The open gallery is held, so the garbage collector leaves it alone
    engine.collectGarbage()
    wait(10)
    assert not sip.isdeleted(window) and window.isVisible()
    press(window, Qt.Key.Key_Escape)
    until(lambda: QQmlProperty.read(widget, "opened") is None)
    assert desktop.set == []
    sip.delete(widget)
    sip.delete(host)


def test_a_refused_pick_keeps_the_gallery_open(desktop: FakeDesktop, folder: Path, monkeypatch: pytest.MonkeyPatch):
    widget, host, _engine, warnings = load_widget(folder)
    window = open_gallery(widget)
    # A transition still playing
    monkeypatch.setattr(WallpaperManager, "_engine", FakeEngine("wallpaper 1.png", "circle", 800, ""))
    press(window, Qt.Key.Key_Return)
    # Longer than the gallery takes to fade out and close
    wait(400)
    assert desktop.set == [] and QQmlProperty.read(widget, "opened") is window and window.isVisible()
    monkeypatch.setattr(WallpaperManager, "_engine", None)
    press(window, Qt.Key.Key_Return)
    assert desktop.set == [(None, "wallpaper 2.png")]
    until(lambda: QQmlProperty.read(widget, "opened") is None)
    assert not warnings
    sip.delete(widget)
    sip.delete(host)


def test_reopening_after_setting_a_wallpaper_shows_the_new_one(desktop: FakeDesktop, folder: Path):
    widget, host, _engine, warnings = load_widget(folder)
    [library] = widget.findChildren(WallpaperLibrary)
    window = open_gallery(widget)
    press(window, Qt.Key.Key_End)
    press(window, Qt.Key.Key_Return)
    until(lambda: QQmlProperty.read(widget, "opened") is None)

    window = open_gallery(widget)
    assert QQmlProperty.read(gallery_list(window), "selected") == 2
    until(lambda: not library.property("scanning"))
    assert QQmlProperty.read(gallery_list(window), "selected") == 2
    assert not warnings
    sip.delete(widget)
    sip.delete(host)


@pytest.mark.parametrize("moved", [False, True])
def test_a_rescan_finding_another_wallpaper_recentres_unless_the_user_moved(
    desktop: FakeDesktop, folder: Path, moved: bool
):
    widget, host, _engine, _warnings = load_widget(folder)
    [library] = widget.findChildren(WallpaperLibrary)
    window = open_gallery(widget)
    until(lambda: not library.property("scanning"))
    view = gallery_list(window)
    if moved:
        press(window, Qt.Key.Key_Right)
    # Changed outside YASB, such as in Windows settings
    desktop.shown = str(folder / "wallpaper 1.png")
    library.refresh()
    until(lambda: not library.property("scanning"))
    wait(10)
    assert QQmlProperty.read(view, "selected") == (2 if moved else 0)
    sip.delete(widget)
    sip.delete(host)
