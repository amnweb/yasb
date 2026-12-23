import math
import random
from collections.abc import Callable
from dataclasses import dataclass
from datetime import timedelta
from typing import Any

from winrt.windows.foundation.numerics import Matrix4x4
from winrt.windows.ui import Color
from winrt.windows.ui.composition import (
    CompositionBackfaceVisibility,
    CompositionEasingFunction,
    CompositionMappingMode,
    CompositionStretch,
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
_DIVE_ZOOM = 1.6
_DIVE_FADE = 0.34
_DIVE_MIDDLE = 0.1
_DIVE_CORNERS = 0.34
_DIVE_STOPS = 5
_TRANSFORM_FRAMES = 27
# How much of the time one panel takes to open, turn over and lock
_TRANSFORM_PANEL = 0.54
_DROPS_LANDED = 0.55
# How far inside the drop each of its layers starts, and how much it bends the wallpaper; the first is a rim of light
_DROP_LAYERS = ((0, 0), (0.0014, 0.55), (0.0069, 1), (0.0124, 0.8), (0.0179, 0.5), (0.0234, 0.22), (0.0289, 0))
_DROP_PUSH = 0.016
_DROP_LIGHT = 0.22
_DROP_FRAMES = 16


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


def _dive(scene: Scene) -> None:
    compositor = scene.compositor
    width, height = scene.width, scene.height
    center = (width / 2, height / 2, 0)
    linear, rush, soft = (
        compositor.create_linear_easing_function(),
        compositor.create_cubic_bezier_easing_function((0.42, 0), (0.12, 1)),
        compositor.create_cubic_bezier_easing_function((1 / 3, 0), (2 / 3, 1)),
    )
    new = compositor.create_container_visual()
    new.size = (width, height)
    # Mirrored past its edges, without the outer pixel, which Windows mixes with other surfaces when it scales them
    for column in (-1, 1, 0):
        for row in (-1, 1, 0):
            visual = compositor.create_sprite_visual()
            visual.size = (width, height)
            visual.brush = scene.new
            visual.center_point = center
            visual.offset = (column * (width - 3), row * (height - 3), 0)
            visual.scale = (-1 if column else 1, -1 if row else 1, 1)
            visual.clip = compositor.create_inset_clip(1, 1, 1, 1)
            new.children.insert_at_top(visual)
    old = compositor.create_sprite_visual()
    old.size = (width, height)
    # The middle of the old wallpaper fades first
    fade = compositor.create_radial_gradient_brush()
    for stop in range(_DIVE_STOPS):
        far = stop / (_DIVE_STOPS - 1)
        start = _DIVE_MIDDLE + (_DIVE_CORNERS - _DIVE_MIDDLE) * far
        shown, gone = Color(a=255, r=0, g=0, b=0), Color(a=0, r=0, g=0, b=0)
        color = compositor.create_color_gradient_stop(far, shown)
        color.start_animation(
            "Color",
            _keyframes(
                scene,
                compositor.create_color_key_frame_animation(),
                [(start, shown, linear), (start + _DIVE_FADE, gone, soft)],
            ),
        )
        fade.color_stops.append(color)
    old.brush = mask = compositor.create_mask_brush()
    mask.source = scene.old.brush
    mask.mask = fade
    for visual, smallest in ((new, 1 / _DIVE_ZOOM), (old, 1)):
        visual.center_point = center
        largest = smallest * _DIVE_ZOOM
        visual.start_animation(
            "Scale",
            _keyframes(
                scene,
                compositor.create_vector3_key_frame_animation(),
                [(0.0, (smallest, smallest, 1), linear), (1.0, (largest, largest, 1), rush)],
            ),
        )
        scene.monitor.children.insert_at_top(visual)


def _transform(scene: Scene) -> None:
    compositor = scene.compositor
    width, height = scene.width, scene.height
    unit = min(width, height) / 1080
    thick, slide, lift = 44 * unit, 40 * unit, 230 * unit
    linear = compositor.create_linear_easing_function()

    # Cut into blocks, which are cut into panels; the blocks open in a wave from one side
    side = random.choice((0, width))
    panels: list[tuple[float, float, float, float, float, tuple[int, int]]] = []
    pending = [(0.0, 0.0, float(width), float(height), 0.0, (0, 0))]
    while pending:
        x, y, w, h, start, way = pending.pop()
        wide = w > h * random.uniform(0.8, 1.4)
        least = (62_000 if any(way) else 330_000) * unit**2 * random.uniform(0.75, 1.45)
        if w * h >= least and (w if wide else h) >= 260 * unit:
            cut = round((w if wide else h) * random.choice((0.38, 0.5, 0.62)))
            pending.append((x, y, cut, h, start, way) if wide else (x, y, w, cut, start, way))
            pending.append((x + cut, y, w - cut, h, start, way) if wide else (x, y + cut, w, h - cut, start, way))
        elif not any(way):
            far = math.hypot(x + w / 2 - side, (y + h / 2 - height / 2) * 0.8) / math.hypot(width, height * 0.4)
            pending.append((x, y, w, h, min(1, far), random.choice(((-1, 0), (1, 0), (0, -1), (0, 1)))))
        else:
            panels.append((x, y, w, h, (1 - _TRANSFORM_PANEL) * (0.8 * start + 0.18 * random.random()), way))

    turn, shade, metal, rim, light, dark = (compositor.create_scalar_key_frame_animation() for _ in range(6))
    shrink = compositor.create_vector3_key_frame_animation()
    moves = {way: compositor.create_vector3_key_frame_animation() for way in ((-1, 0), (1, 0), (0, -1), (0, 1))}
    for frame in range(_TRANSFORM_FRAMES + 1):
        at = frame / _TRANSFORM_FRAMES
        turned = min(1, max(0, (at - 0.22) / 0.67))
        lock = max(0, (at - 0.83) / 0.17)
        opened = (1 - (1 - min(1, at / 0.18)) ** 3) * (1 - lock**3)
        high = math.sin(math.pi * min(1, turned / 0.86))
        # Swings a little too far and settles
        swing = min(1, turned / 0.72)
        settle = max(0, (turned - 0.72) / 0.28)
        angle = 180 * (1.035 * (swing**2 * (3 - 2 * swing)) ** 1.25 - 0.035 * settle**2 * (3 - 2 * settle))
        turn.insert_key_frame(at, angle, linear)
        shade.insert_key_frame(at, 0.2 * opened + 0.6 * abs(math.sin(math.radians(angle))), linear)
        metal.insert_key_frame(at, min(1, opened * 4), linear)
        dark.insert_key_frame(at, 1 if frame else 0, linear)
        rim.insert_key_frame(at, 0.5 * opened, linear)
        light.insert_key_frame(at, min(1, 0.75 * opened + 0.6 * math.sin(math.pi * lock)), linear)
        shrink.insert_key_frame(at, (1 - 0.06 * opened, 1 - 0.06 * opened, 1), linear)
        for (across, down), move in moves.items():
            push = slide * opened * (1 - 0.4 * high)
            move.insert_key_frame(
                at, (across * push, down * push, lift * high - thick / 2 - 46 * unit * opened), linear
            )

    black = compositor.create_color_brush(Color(a=255, r=0, g=0, b=0))
    steel = compositor.create_linear_gradient_brush()
    for at, grey in ((0, 48), (0.45, 136), (0.52, 185), (1, 59)):
        steel.color_stops.append(
            compositor.create_color_gradient_stop(at, Color(a=255, r=grey - 5, g=grey, b=grey + 7))
        )
    glows = [compositor.create_linear_gradient_brush() for _ in range(2)]
    glows[0].end_point, glows[1].end_point = (1, 0), (0, 1)
    for glow in glows:
        for at, alpha in ((0, 110), (0.05, 45), (0.12, 0), (0.88, 0), (0.95, 45), (1, 110)):
            glow.color_stops.append(compositor.create_color_gradient_stop(at, Color(a=alpha, r=60, g=190, b=255)))
    edge, line = compositor.create_nine_grid_brush(), compositor.create_nine_grid_brush()
    for frame, thickness, color in (
        (edge, 1.5 * unit, Color(a=255, r=255, g=255, b=255)),
        (line, 2 * unit, Color(a=255, r=127, g=227, b=255)),
    ):
        frame.source = compositor.create_color_brush(color)
        frame.set_insets(thickness)
        frame.is_center_hollow = True

    floor = compositor.create_container_visual()
    space = compositor.create_container_visual()
    # The perspective, looking at the middle of the screen
    depth = -1 / (2200 * unit)
    space.transform_matrix = Matrix4x4(
        1, 0, 0, 0, 0, 1, 0, 0, width / 2 * depth, height / 2 * depth, 1, depth, 0, 0, 0, 1
    )
    old = scene.old.brush.as_(CompositionSurfaceBrush).surface
    # The first to open lie on top
    for x, y, w, h, start, way in sorted(panels, key=lambda panel: -panel[4]):
        for animation in (turn, shade, metal, rim, light, dark, shrink, moves[way]):
            animation.delay_time = scene.duration * start
            animation.duration = scene.duration * _TRANSFORM_PANEL
        for brush, animation in ((black, dark), (glows[0], light), (glows[1], light), (line, light)):
            visual = compositor.create_sprite_visual()
            visual.offset = (x, y, 0)
            visual.size = (w, h)
            visual.brush = brush
            visual.opacity = 0
            visual.start_animation("Opacity", animation)
            floor.children.insert_at_top(visual)

        place = compositor.create_container_visual()
        place.offset = (x, y, 0)
        space.children.insert_at_top(place)
        panel = compositor.create_container_visual()
        panel.size = (w, h)
        panel.center_point = (w / 2, h / 2, 0)
        panel.offset = (0, 0, -thick / 2)
        across = random.random() < (0.75 if w > h * 1.15 else 0.3)
        panel.rotation_axis = axis = (1, 0, 0) if across else (0, 1, 0)
        panel.backface_visibility = CompositionBackfaceVisibility.HIDDEN
        panel.start_animation("RotationAngleInDegrees", turn)
        panel.start_animation("Scale", shrink)
        panel.start_animation("Offset", moves[way])
        place.children.insert_at_top(panel)
        for tilt, along, deep in (((1, 0, 0), w, h), ((0, 1, 0), h, w)):
            for angle in (90, -90):
                visual = compositor.create_sprite_visual()
                visual.size = (along, thick) if tilt[0] else (thick, along)
                visual.brush = steel
                visual.anchor_point = (0.5, 0.5)
                sign = angle / 90
                visual.offset = (w / 2 + tilt[1] * sign * deep / 2, h / 2 - tilt[0] * sign * deep / 2, 0)
                visual.rotation_axis = tilt
                visual.rotation_angle_in_degrees = angle
                visual.opacity = 0
                visual.start_animation("Opacity", metal)
                panel.children.insert_at_top(visual)
        for surface, angle in ((old, 0), (scene.new.surface, 180)):
            face = compositor.create_sprite_visual()
            face.size = (w, h)
            face.brush = picture = compositor.create_surface_brush(surface)
            picture.stretch = CompositionStretch.NONE
            picture.horizontal_alignment_ratio = picture.vertical_alignment_ratio = 0
            picture.offset = (-x, -y)
            face.center_point = (w / 2, h / 2, 0)
            face.rotation_axis = axis
            face.rotation_angle_in_degrees = angle
            face.offset = (0, 0, -thick / 2 if angle else thick / 2)
            for brush, animation in ((black, shade), (edge, rim)):
                visual = compositor.create_sprite_visual()
                visual.size = (w, h)
                visual.brush = brush
                visual.opacity = 0
                visual.start_animation("Opacity", animation)
                face.children.insert_at_top(visual)
            panel.children.insert_at_top(face)
    scene.monitor.children.insert_at_top(floor)
    scene.monitor.children.insert_at_top(space)
    # The whole wallpaper once every panel is locked, without the cuts between them
    whole = scene.reveal()
    whole.opacity = 0
    whole.start_animation(
        "Opacity",
        _keyframes(scene, compositor.create_scalar_key_frame_animation(), [(0.99, 0.0, linear), (1.0, 1.0, linear)]),
    )


def _drops(scene: Scene) -> None:
    compositor = scene.compositor
    linear = compositor.create_linear_easing_function()
    columns, rows = (5, 3) if scene.width >= scene.height else (3, 5)
    width, height = scene.width / columns, scene.height / rows
    places = [
        ((column + random.random()) * width, (row + random.random()) * height)
        for column in range(columns)
        for row in range(rows)
    ]
    # Covers a drop's own part of the screen, wherever in it the drop lands
    radius = math.hypot(width, height)
    middle = places.pop(len(places) // 2)
    random.shuffle(places)
    light = compositor.create_scalar_key_frame_animation()
    edges = [compositor.create_vector2_key_frame_animation() for _ in _DROP_LAYERS]
    bends = [compositor.create_vector2_key_frame_animation() for _ in _DROP_LAYERS]
    for frame in range(_DROP_FRAMES + 1):
        at = frame / _DROP_FRAMES
        grown = radius * (1 - (1 - at) ** 1.7)
        calm = (1 - at) ** 1.2
        light.insert_key_frame(at, _DROP_LIGHT * calm, linear)
        for layer, (inset, bend) in enumerate(_DROP_LAYERS):
            size = max(0.0, grown - inset * scene.height)
            bent = 1 + min(0.6, _DROP_PUSH * scene.height * bend * calm / max(size, 1))
            edges[layer].insert_key_frame(at, (size / radius, size / radius), linear)
            bends[layer].insert_key_frame(at, (bent, bent), linear)
    for index, place in enumerate((middle, *places)):
        start = _DROPS_LANDED * (index / len(places)) ** 0.62
        for animation in (light, *edges, *bends):
            animation.delay_time = scene.duration * start
            animation.duration = scene.duration * (1 - start)
        for layer, (_, bend) in enumerate(_DROP_LAYERS):
            ellipse = compositor.create_ellipse_geometry()
            ellipse.center = place
            ellipse.radius = (radius, radius)
            if layer == 0:
                circle = compositor.create_sprite_shape(ellipse)
                circle.stroke_brush = compositor.create_color_brush(Color(a=255, r=255, g=255, b=255))
                circle.stroke_thickness = _DROP_LAYERS[1][0] * scene.height
                circle.is_stroke_non_scaling = True
                circle.center_point = place
                circle.scale = (0, 0)
                circle.start_animation("Scale", edges[layer])
                rim = compositor.create_shape_visual()
                rim.size = (scene.width, scene.height)
                rim.shapes.append(circle)
                rim.opacity = 0
                rim.start_animation("Opacity", light)
                scene.monitor.children.insert_at_top(rim)
                continue
            visual = scene.reveal()
            visual.clip = clip = compositor.create_geometric_clip(ellipse)
            clip.center_point = place
            clip.scale = (0, 0)
            clip.start_animation("Scale", edges[layer])
            if bend:
                visual.brush = brush = compositor.create_surface_brush(scene.new.surface)
                brush.center_point = place
                brush.start_animation("Scale", bends[layer])


TRANSITIONS: dict[str, Callable[[Scene], None]] = {
    "circle": _circle,
    "circle_top": _circle_top,
    "diamond": _diamond,
    "split": _split,
    "zoom": _zoom,
    "hyperspeed": _hyperspeed,
    "sweep": _sweep,
    "drops": _drops,
    "dive": _dive,
    "transform": _transform,
}
