import math
from collections.abc import Callable
from dataclasses import dataclass
from datetime import timedelta
from typing import Any

from winrt.windows.ui import Color
from winrt.windows.ui.composition import (
    CompositionEasingFunction,
    CompositionMappingMode,
    CompositionSurfaceBrush,
    Compositor,
    ContainerVisual,
    SpriteVisual,
)

_ZOOM_FROM = 1.5
_ZOOM_SHOWN = 83 / 250
_HYPERSPEED_COPIES = 8
_HYPERSPEED_RUSH = 1.6
_HYPERSPEED_SPREAD = 0.35
_HYPERSPEED_SWAP = 0.2
_SWEEP_LEAN = 20
_SWEEP_BAND = 0.35


@dataclass
class Scene:
    compositor: Compositor
    monitor: ContainerVisual
    old: SpriteVisual
    new: CompositionSurfaceBrush
    width: int
    height: int
    duration: timedelta

    def reveal(self) -> SpriteVisual:
        visual = self.compositor.create_sprite_visual()
        visual.size = (self.width, self.height)
        visual.brush = self.new
        self.monitor.children.insert_at_top(visual)
        return visual

    def ease(self, animation: Any, start: Any, end: Any) -> Any:
        animation.insert_key_frame(0.0, start)
        animation.insert_key_frame(
            1.0, end, self.compositor.create_cubic_bezier_easing_function((1 / 3, 2 / 3), (2 / 3, 1.0))
        )
        animation.duration = self.duration
        return animation


def _grow_circle(scene: Scene, cx: int, cy: int) -> None:
    reach = max(math.hypot(x - cx, y - cy) for x in (0, scene.width) for y in (0, scene.height))
    ellipse = scene.compositor.create_ellipse_geometry()
    ellipse.center = (cx, cy)
    ellipse.radius = (0.0, 0.0)
    ellipse.start_animation(
        "Radius", scene.ease(scene.compositor.create_vector2_key_frame_animation(), (0.0, 0.0), (reach, reach))
    )
    scene.reveal().clip = scene.compositor.create_geometric_clip(ellipse)


def _circle(scene: Scene) -> None:
    # Rounded down as the GDI version did
    _grow_circle(scene, scene.width // 2, scene.height // 2)


def _circle_top(scene: Scene) -> None:
    _grow_circle(scene, scene.width // 2, 0)


def _diamond(scene: Scene) -> None:
    cx, cy = scene.width // 2, scene.height // 2
    side = (max(cx, scene.width - cx) + max(cy, scene.height - cy)) * math.sqrt(2)
    square = scene.compositor.create_rectangle_geometry()
    square.offset = (cx - side / 2, cy - side / 2)
    square.size = (side, side)
    diamond = scene.compositor.create_geometric_clip(square)
    diamond.center_point = (cx, cy)
    diamond.rotation_angle_in_degrees = 45
    diamond.scale = (0.0, 0.0)
    diamond.start_animation(
        "Scale", scene.ease(scene.compositor.create_vector2_key_frame_animation(), (0.0, 0.0), (1.0, 1.0))
    )
    scene.reveal().clip = diamond


def _split(scene: Scene) -> None:
    height = scene.height
    top, bottom = scene.compositor.create_inset_clip(), scene.compositor.create_inset_clip()
    top.bottom_inset = bottom.top_inset = height
    top.start_animation(
        "BottomInset", scene.ease(scene.compositor.create_scalar_key_frame_animation(), height, height / 2)
    )
    bottom.start_animation(
        "TopInset", scene.ease(scene.compositor.create_scalar_key_frame_animation(), height, height / 2)
    )
    scene.reveal().clip = top
    scene.reveal().clip = bottom


def _keyframes(scene: Scene, animation: Any, frames: list[tuple[float, Any, CompositionEasingFunction]]) -> Any:
    if frames[0][0] > 0:
        animation.insert_key_frame(0.0, frames[0][1])
    for progress, value, easing in frames:
        animation.insert_key_frame(progress, value, easing)
    if frames[-1][0] < 1:
        animation.insert_key_frame(1.0, frames[-1][1])
    animation.duration = scene.duration
    return animation


def _zoom(scene: Scene) -> None:
    compositor = scene.compositor
    linear = compositor.create_linear_easing_function()
    visual = scene.reveal()
    visual.center_point = (scene.width / 2, scene.height / 2, 0)
    visual.scale = (_ZOOM_FROM, _ZOOM_FROM, 1)
    visual.opacity = 0
    visual.start_animation(
        "Scale", scene.ease(compositor.create_vector3_key_frame_animation(), (_ZOOM_FROM, _ZOOM_FROM, 1), (1, 1, 1))
    )
    visual.start_animation(
        "Opacity",
        _keyframes(
            scene, compositor.create_scalar_key_frame_animation(), [(0.0, 0.0, linear), (_ZOOM_SHOWN, 1.0, linear)]
        ),
    )


def _hyperspeed(scene: Scene) -> None:
    compositor = scene.compositor
    width, height = scene.width, scene.height
    linear, entering, leaving = (
        compositor.create_linear_easing_function(),
        compositor.create_cubic_bezier_easing_function((0, 0), (0, 1)),
        compositor.create_cubic_bezier_easing_function((1, 0), (1, 1)),
    )
    middle, swap = 0.5, _HYPERSPEED_SWAP / 2

    def streaks(brush: Any, frames: Callable[[float], list[tuple[float, Any, CompositionEasingFunction]]]) -> Any:
        group = compositor.create_container_visual()
        group.size = (width, height)
        for copy in range(_HYPERSPEED_COPIES):
            visual = compositor.create_sprite_visual()
            visual.size = (width, height)
            visual.brush = brush
            visual.center_point = (width / 2, height / 2, 0)
            visual.opacity = 1 / (copy + 1)
            visual.start_animation(
                "Scale",
                _keyframes(
                    scene,
                    compositor.create_vector3_key_frame_animation(),
                    frames(1 + _HYPERSPEED_SPREAD * copy / (_HYPERSPEED_COPIES - 1)),
                ),
            )
            group.children.insert_at_top(visual)
        scene.monitor.children.insert_at_top(group)
        return group

    streaks(
        scene.old.brush,
        lambda spread: [(0.0, (1, 1, 1), linear), (middle, (_HYPERSPEED_RUSH * spread,) * 2 + (1,), leaving)],
    )
    new = streaks(
        scene.new,
        lambda spread: [(middle, (_HYPERSPEED_RUSH * spread,) * 2 + (1,), linear), (1.0, (1, 1, 1), entering)],
    )
    new.opacity = 0
    new.start_animation(
        "Opacity",
        _keyframes(
            scene,
            compositor.create_scalar_key_frame_animation(),
            [(middle - swap, 0.0, linear), (middle + swap, 1.0, linear)],
        ),
    )


def _sweep(scene: Scene) -> None:
    compositor = scene.compositor
    lean = math.radians(_SWEEP_LEAN)
    across = (math.cos(lean), math.sin(lean))
    band = _SWEEP_BAND * scene.width
    travel = scene.width * across[0] + scene.height * across[1] + band
    fade = compositor.create_linear_gradient_brush()
    fade.mapping_mode = CompositionMappingMode.ABSOLUTE
    fade.start_point = (-band * across[0], -band * across[1])
    fade.end_point = (0, 0)
    fade.color_stops.append(compositor.create_color_gradient_stop(0.0, Color(a=255, r=0, g=0, b=0)))
    fade.color_stops.append(compositor.create_color_gradient_stop(1.0, Color(a=0, r=0, g=0, b=0)))
    linear = compositor.create_linear_easing_function()
    fade.start_animation(
        "Offset",
        _keyframes(
            scene,
            compositor.create_vector2_key_frame_animation(),
            [(0.0, (0.0, 0.0), linear), (1.0, (travel * across[0], travel * across[1]), linear)],
        ),
    )
    reveal = compositor.create_mask_brush()
    reveal.source = scene.new
    reveal.mask = fade
    scene.reveal().brush = reveal


TRANSITIONS: dict[str, Callable[[Scene], None]] = {
    "circle": _circle,
    "circle_top": _circle_top,
    "diamond": _diamond,
    "split": _split,
    "zoom": _zoom,
    "hyperspeed": _hyperspeed,
    "sweep": _sweep,
}
