#include "services/wallpapers/transition_effects.h"

#include <QRandomGenerator>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.h>

#include <numbers>

using namespace transition_effects;
using composition::CompositionBrush;
using composition::CompositionEasingFunction;
using winrt::Windows::Foundation::Numerics::float2;
using winrt::Windows::Foundation::Numerics::float3;
using winrt::Windows::UI::Color;

namespace {

using Effect = void (*)(const Scene &);

constexpr Color BLACK{255, 0, 0, 0};
constexpr Color CLEAR{0, 0, 0, 0};
constexpr Color WHITE{255, 255, 255, 255};

float width(const Scene &scene)
{
    return float(scene.size.width());
}

float height(const Scene &scene)
{
    return float(scene.size.height());
}

double random(double from, double to)
{
    return from + (to - from) * QRandomGenerator::global()->generateDouble();
}

template<typename T, size_t Count>
T oneOf(const std::array<T, Count> &choices)
{
    return choices[QRandomGenerator::global()->bounded(quint32(Count))];
}

composition::SpriteVisual sprite(const Scene &scene, const CompositionBrush &brush, float2 size)
{
    const auto visual = scene.compositor.CreateSpriteVisual();
    visual.Size(size);
    visual.Brush(brush);
    return visual;
}

// Adds the new wallpaper above everything else
composition::SpriteVisual reveal(const Scene &scene, const CompositionBrush &brush = nullptr)
{
    const auto visual = sprite(scene, brush ? brush : scene.wallpaper, {width(scene), height(scene)});
    scene.monitor.Children().InsertAtTop(visual);
    return visual;
}

// Animates a property from start to end with an ease-out curve
template<typename Animation, typename Value>
void ease(const Scene &scene, const composition::CompositionObject &object, const wchar_t *property,
          const Animation &animation, Value start, Value end)
{
    animation.InsertKeyFrame(0, start);
    animation.InsertKeyFrame(1, end,
                             scene.compositor.CreateCubicBezierEasingFunction({1 / 3.f, 2 / 3.f}, {2 / 3.f, 1}));
    animation.Duration(scene.duration);
    object.StartAnimation(property, animation);
}

template<typename Value>
struct KeyFrame
{
    float at;
    Value value;
    CompositionEasingFunction easing;
};

// Animates a property with keyframes. Before the first and after the last one, their values are used.
template<typename Value, typename Animation>
void animate(const Scene &scene, const composition::CompositionObject &object, const wchar_t *property,
             const Animation &animation, std::initializer_list<KeyFrame<Value>> frames)
{
    const KeyFrame<Value> &first = *frames.begin(), &last = *std::prev(frames.end());
    if (first.at > 0)
        animation.InsertKeyFrame(0, first.value);
    for (const KeyFrame<Value> &frame : frames)
        animation.InsertKeyFrame(frame.at, frame.value, frame.easing);
    if (last.at < 1)
        animation.InsertKeyFrame(1, last.value);
    animation.Duration(scene.duration);
    object.StartAnimation(property, animation);
}

void growCircle(const Scene &scene, float2 center)
{
    // The distance to the farthest corner
    const float reach = std::hypot(std::max(center.x, width(scene) - center.x),
                                   std::max(center.y, height(scene) - center.y));
    const auto ellipse = scene.compositor.CreateEllipseGeometry();
    ellipse.Center(center);
    ellipse.Radius({0, 0});
    ease(scene, ellipse, L"Radius", scene.compositor.CreateVector2KeyFrameAnimation(), float2(0, 0),
         float2(reach, reach));
    reveal(scene).Clip(scene.compositor.CreateGeometricClip(ellipse));
}

void circle(const Scene &scene)
{
    growCircle(scene, {float(scene.size.width() / 2), float(scene.size.height() / 2)});
}

void circleTop(const Scene &scene)
{
    growCircle(scene, {float(scene.size.width() / 2), 0});
}

void diamond(const Scene &scene)
{
    const float2 center(float(scene.size.width() / 2), float(scene.size.height() / 2));
    const float side = (width(scene) - center.x + height(scene) - center.y) * std::numbers::sqrt2_v<float>;
    const auto square = scene.compositor.CreateRectangleGeometry();
    square.Offset({center.x - side / 2, center.y - side / 2});
    square.Size({side, side});
    const auto clip = scene.compositor.CreateGeometricClip(square);
    clip.CenterPoint(center);
    clip.RotationAngleInDegrees(45);
    clip.Scale({0, 0});
    ease(scene, clip, L"Scale", scene.compositor.CreateVector2KeyFrameAnimation(), float2(0, 0), float2(1, 1));
    reveal(scene).Clip(clip);
}

void split(const Scene &scene)
{
    const float whole = height(scene);
    const auto top = scene.compositor.CreateInsetClip();
    const auto bottom = scene.compositor.CreateInsetClip();
    top.BottomInset(whole);
    bottom.TopInset(whole);
    ease(scene, top, L"BottomInset", scene.compositor.CreateScalarKeyFrameAnimation(), whole, whole / 2);
    ease(scene, bottom, L"TopInset", scene.compositor.CreateScalarKeyFrameAnimation(), whole, whole / 2);
    reveal(scene).Clip(top);
    reveal(scene).Clip(bottom);
}

void zoom(const Scene &scene)
{
    constexpr float FROM = 1.5f;
    constexpr float SHOWN = 83 / 250.f;
    const auto linear = scene.compositor.CreateLinearEasingFunction();
    const auto visual = reveal(scene);
    visual.CenterPoint({width(scene) / 2, height(scene) / 2, 0});
    visual.Scale({FROM, FROM, 1});
    visual.Opacity(0);
    ease(scene, visual, L"Scale", scene.compositor.CreateVector3KeyFrameAnimation(), float3(FROM, FROM, 1),
         float3(1, 1, 1));
    animate<float>(scene, visual, L"Opacity", scene.compositor.CreateScalarKeyFrameAnimation(),
                   {{0, 0, linear}, {SHOWN, 1, linear}});
}

// Copies of the wallpaper with increasing distance look like motion blur
void hyperspeed(const Scene &scene)
{
    constexpr int COPIES = 8;
    constexpr float RUSH = 1.6f;
    constexpr float SPREAD = 0.35f;
    constexpr float MIDDLE = 0.5f;
    constexpr float HALF_SWAP = 0.1f;
    const auto &compositor = scene.compositor;
    const auto linear = compositor.CreateLinearEasingFunction();
    const auto entering = compositor.CreateCubicBezierEasingFunction({0, 0}, {0, 1});
    const auto leaving = compositor.CreateCubicBezierEasingFunction({1, 0}, {1, 1});

    const auto streaks = [&](const CompositionBrush &brush, bool isNew) {
        const auto group = compositor.CreateContainerVisual();
        group.Size({width(scene), height(scene)});
        for (int copy = 0; copy < COPIES; ++copy) {
            const auto visual = sprite(scene, brush, group.Size());
            visual.CenterPoint({width(scene) / 2, height(scene) / 2, 0});
            visual.Opacity(1.f / float(copy + 1));
            const float grown = RUSH * (1 + SPREAD * float(copy) / (COPIES - 1));
            const auto animation = compositor.CreateVector3KeyFrameAnimation();
            if (isNew)
                animate<float3>(scene, visual, L"Scale", animation,
                                {{MIDDLE, {grown, grown, 1}, linear}, {1, {1, 1, 1}, entering}});
            else
                animate<float3>(scene, visual, L"Scale", animation,
                                {{0, {1, 1, 1}, linear}, {MIDDLE, {grown, grown, 1}, leaving}});
            group.Children().InsertAtTop(visual);
        }
        scene.monitor.Children().InsertAtTop(group);
        return group;
    };
    streaks(scene.old.Brush(), false);
    const auto shown = streaks(scene.wallpaper, true);
    shown.Opacity(0);
    animate<float>(scene, shown, L"Opacity", compositor.CreateScalarKeyFrameAnimation(),
                   {{MIDDLE - HALF_SWAP, 0, linear}, {MIDDLE + HALF_SWAP, 1, linear}});
}

// A soft diagonal edge that moves across the screen
void sweep(const Scene &scene)
{
    constexpr float LEAN = 20 * std::numbers::pi_v<float> / 180;
    const auto &compositor = scene.compositor;
    const float2 across(std::cos(LEAN), std::sin(LEAN));
    const float band = 0.35f * width(scene);
    const float travel = width(scene) * across.x + height(scene) * across.y + band;
    const auto edge = compositor.CreateLinearGradientBrush();
    edge.MappingMode(composition::CompositionMappingMode::Absolute);
    edge.StartPoint(across * -band);
    edge.EndPoint({0, 0});
    edge.ColorStops().Append(compositor.CreateColorGradientStop(0, BLACK));
    edge.ColorStops().Append(compositor.CreateColorGradientStop(1, CLEAR));
    const auto linear = compositor.CreateLinearEasingFunction();
    animate<float2>(scene, edge, L"Offset", compositor.CreateVector2KeyFrameAnimation(),
                    {{0, {0, 0}, linear}, {1, across * travel, linear}});
    const auto mask = compositor.CreateMaskBrush();
    mask.Source(scene.wallpaper);
    mask.Mask(edge);
    reveal(scene, mask);
}

// Zooms through the center of the old wallpaper into the new one
void dive(const Scene &scene)
{
    constexpr float ZOOM = 1.6f;
    constexpr float FADE = 0.34f;
    // When the center and the corners of the old wallpaper start to fade out
    constexpr float FIRST = 0.1f;
    constexpr float LAST = 0.34f;
    constexpr int STOPS = 5;
    const auto &compositor = scene.compositor;
    const float3 center(width(scene) / 2, height(scene) / 2, 0);
    const auto linear = compositor.CreateLinearEasingFunction();
    const auto rush = compositor.CreateCubicBezierEasingFunction({0.42f, 0}, {0.12f, 1});
    const auto soft = compositor.CreateCubicBezierEasingFunction({1 / 3.f, 0}, {2 / 3.f, 1});

    const auto shown = compositor.CreateContainerVisual();
    shown.Size({width(scene), height(scene)});
    // Mirrors the picture beyond its edges. The outermost pixel is left out, because Windows blends it with other
    // surfaces when scaling.
    for (const int column : {-1, 1, 0}) {
        for (const int row : {-1, 1, 0}) {
            const auto visual = sprite(scene, scene.wallpaper, shown.Size());
            visual.CenterPoint(center);
            visual.Offset({float(column) * (width(scene) - 3), float(row) * (height(scene) - 3), 0});
            visual.Scale({column != 0 ? -1.f : 1.f, row != 0 ? -1.f : 1.f, 1});
            visual.Clip(compositor.CreateInsetClip(1, 1, 1, 1));
            shown.Children().InsertAtTop(visual);
        }
    }
    const auto fade = compositor.CreateRadialGradientBrush();
    for (int stop = 0; stop < STOPS; ++stop) {
        const float far = float(stop) / (STOPS - 1);
        const float start = FIRST + (LAST - FIRST) * far;
        const auto color = compositor.CreateColorGradientStop(far, BLACK);
        animate<Color>(scene, color, L"Color", compositor.CreateColorKeyFrameAnimation(),
                       {{start, BLACK, linear}, {start + FADE, CLEAR, soft}});
        fade.ColorStops().Append(color);
    }
    const auto mask = compositor.CreateMaskBrush();
    mask.Source(scene.old.Brush());
    mask.Mask(fade);
    const auto gone = sprite(scene, mask, shown.Size());

    const auto grow = [&](const composition::Visual &visual, float from) {
        visual.CenterPoint(center);
        animate<float3>(scene, visual, L"Scale", compositor.CreateVector3KeyFrameAnimation(),
                        {{0, {from, from, 1}, linear}, {1, {from * ZOOM, from * ZOOM, 1}, rush}});
        scene.monitor.Children().InsertAtTop(visual);
    };
    grow(shown, 1 / ZOOM);
    grow(gone, 1);
}

// Cuts the wallpaper into panels that open, flip in a wave and close again with the new wallpaper on the back
class Transform
{
public:
    explicit Transform(const Scene &scene)
        : m_scene(scene)
        , m_compositor(scene.compositor)
        , m_unit(std::min(width(scene), height(scene)) / 1080)
    {
    }

    void play()
    {
        makeAnimations();
        makeBrushes();
        const auto floor = m_compositor.CreateContainerVisual();
        const auto space = m_compositor.CreateContainerVisual();
        // The perspective for a viewer in front of the center of the screen
        const float depth = -1 / (2200 * m_unit);
        space.TransformMatrix(
            {1, 0, 0, 0, 0, 1, 0, 0, width(m_scene) / 2 * depth, height(m_scene) / 2 * depth, 1, depth, 0, 0, 0, 1});
        QList<Panel> panels = cut();
        // Panels that open first are on top
        std::ranges::stable_sort(panels, std::greater(), &Panel::start);
        for (const Panel &panel : std::as_const(panels)) {
            setTimes(panel);
            addFloor(floor, panel);
            addPanel(space, panel);
        }
        m_scene.monitor.Children().InsertAtTop(floor);
        m_scene.monitor.Children().InsertAtTop(space);
        // Show the complete wallpaper when all panels have closed, so that the cuts between them aren't visible
        const auto linear = m_compositor.CreateLinearEasingFunction();
        const auto whole = reveal(m_scene);
        whole.Opacity(0);
        animate<float>(m_scene, whole, L"Opacity", m_compositor.CreateScalarKeyFrameAnimation(),
                       {{0.99f, 0, linear}, {1, 1, linear}});
    }

private:
    enum Way { Left, Right, Up, Down, NoWay };

    struct Panel
    {
        double x;
        double y;
        double width;
        double height;
        // When the panel opens, as a fraction of the duration
        double start;
        // The direction in which the panel opens
        Way way;
    };

    static constexpr int FRAMES = 27;
    // The part of the duration that one panel needs to open, flip and close
    static constexpr double PANEL_TIME = 0.54;

    double thickness() const { return 44 * m_unit; }

    // Divides the screen into blocks and the blocks into panels. The blocks open in a wave that starts on one side.
    QList<Panel> cut() const
    {
        const double unit = m_unit, right = width(m_scene), bottom = height(m_scene);
        const double side = oneOf(std::array{0.0, right});
        QList<Panel> panels;
        QList<Panel> pending{{0, 0, right, bottom, 0, NoWay}};
        while (!pending.isEmpty()) {
            Panel part = pending.takeLast();
            const auto [x, y, w, h, start, way] = part;
            const bool isWide = w > h * random(0.8, 1.4);
            const double least = (way != NoWay ? 62'000 : 330'000) * unit * unit * random(0.75, 1.45);
            if (w * h >= least && (isWide ? w : h) >= 260 * unit) {
                const double size = std::round((isWide ? w : h) * oneOf(std::array{0.38, 0.5, 0.62}));
                Panel rest = part;
                if (isWide) {
                    part.width = size;
                    rest.x += size;
                    rest.width -= size;
                } else {
                    part.height = size;
                    rest.y += size;
                    rest.height -= size;
                }
                pending += {part, rest};
            } else if (way == NoWay) {
                const double far = std::hypot(x + w / 2 - side, (y + h / 2 - bottom / 2) * 0.8)
                                   / std::hypot(right, bottom * 0.4);
                part.start = std::min(1.0, far);
                part.way = oneOf(std::array{Left, Right, Up, Down});
                pending.append(part);
            } else {
                part.start = (1 - PANEL_TIME) * (0.8 * start + 0.18 * random(0, 1));
                panels.append(part);
            }
        }
        return panels;
    }

    void makeAnimations()
    {
        const auto linear = m_compositor.CreateLinearEasingFunction();
        for (auto *animation : {&m_turn, &m_shade, &m_metal, &m_rim, &m_light, &m_dark})
            *animation = m_compositor.CreateScalarKeyFrameAnimation();
        m_shrink = m_compositor.CreateVector3KeyFrameAnimation();
        for (auto &move : m_moves)
            move = m_compositor.CreateVector3KeyFrameAnimation();
        constexpr double PI = std::numbers::pi;
        for (int frame = 0; frame <= FRAMES; ++frame) {
            const double at = double(frame) / FRAMES;
            const float key = float(at);
            const double turned = std::clamp((at - 0.22) / 0.67, 0.0, 1.0);
            const double lock = std::max(0.0, (at - 0.83) / 0.17);
            const double opened = (1 - std::pow(1 - std::min(1.0, at / 0.18), 3)) * (1 - std::pow(lock, 3));
            const double high = std::sin(PI * std::min(1.0, turned / 0.86));
            // Overshoots a little before it settles
            const double swing = std::min(1.0, turned / 0.72);
            const double settle = std::max(0.0, (turned - 0.72) / 0.28);
            const double angle = 180
                                 * (1.035 * std::pow(swing * swing * (3 - 2 * swing), 1.25)
                                    - 0.035 * settle * settle * (3 - 2 * settle));
            m_turn.InsertKeyFrame(key, float(angle), linear);
            m_shade.InsertKeyFrame(key, float(0.2 * opened + 0.6 * std::abs(std::sin(angle * PI / 180))), linear);
            m_metal.InsertKeyFrame(key, float(std::min(1.0, opened * 4)), linear);
            m_dark.InsertKeyFrame(key, frame > 0 ? 1.f : 0.f, linear);
            m_rim.InsertKeyFrame(key, float(0.5 * opened), linear);
            m_light.InsertKeyFrame(key, float(std::min(1.0, 0.75 * opened + 0.6 * std::sin(PI * lock))), linear);
            const float shrunk = float(1 - 0.06 * opened);
            m_shrink.InsertKeyFrame(key, float3(shrunk, shrunk, 1), linear);
            const float push = float(40 * m_unit * opened * (1 - 0.4 * high));
            const float up = float(230 * m_unit * high - thickness() / 2 - 46 * m_unit * opened);
            m_moves[Left].InsertKeyFrame(key, float3(-push, 0, up), linear);
            m_moves[Right].InsertKeyFrame(key, float3(push, 0, up), linear);
            m_moves[Up].InsertKeyFrame(key, float3(0, -push, up), linear);
            m_moves[Down].InsertKeyFrame(key, float3(0, push, up), linear);
        }
    }

    void makeBrushes()
    {
        m_black = m_compositor.CreateColorBrush(BLACK);
        const auto stop = [this](const composition::CompositionGradientBrush &brush, float at, Color color) {
            brush.ColorStops().Append(m_compositor.CreateColorGradientStop(at, color));
        };
        m_steel = m_compositor.CreateLinearGradientBrush();
        for (const auto &[at, grey] : {std::pair{0.f, 48}, {0.45f, 136}, {0.52f, 185}, {1.f, 59}})
            stop(m_steel, at, {255, quint8(grey - 5), quint8(grey), quint8(grey + 7)});
        for (size_t index = 0; index < m_glows.size(); ++index) {
            auto &glow = m_glows[index] = m_compositor.CreateLinearGradientBrush();
            glow.EndPoint(index == 0 ? float2(1, 0) : float2(0, 1));
            for (const auto &[at, alpha] :
                 {std::pair{0.f, 110}, {0.05f, 45}, {0.12f, 0}, {0.88f, 0}, {0.95f, 45}, {1.f, 110}})
                stop(glow, at, {quint8(alpha), 60, 190, 255});
        }
        const auto frame = [this](float thickness, Color color) {
            const auto brush = m_compositor.CreateNineGridBrush();
            brush.Source(m_compositor.CreateColorBrush(color));
            brush.SetInsets(thickness);
            brush.IsCenterHollow(true);
            return brush;
        };
        m_edge = frame(1.5f * float(m_unit), WHITE);
        m_line = frame(2 * float(m_unit), {255, 127, 227, 255});
    }

    void setTimes(const Panel &panel)
    {
        const auto part = [this](double of) {
            return std::chrono::duration_cast<winrt::Windows::Foundation::TimeSpan>(m_scene.duration * of);
        };
        const auto set = [&](const composition::KeyFrameAnimation &animation) {
            animation.DelayTime(part(panel.start));
            animation.Duration(part(PANEL_TIME));
        };
        for (const auto &animation : {m_turn, m_shade, m_metal, m_rim, m_light, m_dark})
            set(animation);
        set(m_shrink);
        set(m_moves[size_t(panel.way)]);
    }

    // Creates a layer that is invisible until its animation starts
    composition::SpriteVisual layer(const composition::ContainerVisual &parent, const CompositionBrush &brush,
                                    float2 size, const composition::ScalarKeyFrameAnimation &opacity) const
    {
        const auto visual = sprite(m_scene, brush, size);
        visual.Opacity(0);
        visual.StartAnimation(L"Opacity", opacity);
        parent.Children().InsertAtTop(visual);
        return visual;
    }

    // Adds the background below the panel
    void addFloor(const composition::ContainerVisual &floor, const Panel &panel) const
    {
        const float3 place(float(panel.x), float(panel.y), 0);
        const float2 size(float(panel.width), float(panel.height));
        layer(floor, m_black, size, m_dark).Offset(place);
        layer(floor, m_glows[0], size, m_light).Offset(place);
        layer(floor, m_glows[1], size, m_light).Offset(place);
        layer(floor, m_line, size, m_light).Offset(place);
    }

    void addPanel(const composition::ContainerVisual &space, const Panel &panel) const
    {
        const float w = float(panel.width), h = float(panel.height), thick = float(thickness());
        const auto place = m_compositor.CreateContainerVisual();
        place.Offset({float(panel.x), float(panel.y), 0});
        space.Children().InsertAtTop(place);
        const auto body = m_compositor.CreateContainerVisual();
        body.Size({w, h});
        body.CenterPoint({w / 2, h / 2, 0});
        body.Offset({0, 0, -thick / 2});
        const bool turnsAcross = random(0, 1) < (w > h * 1.15f ? 0.75 : 0.3);
        const float3 axis = turnsAcross ? float3(1, 0, 0) : float3(0, 1, 0);
        body.RotationAxis(axis);
        body.BackfaceVisibility(composition::CompositionBackfaceVisibility::Hidden);
        body.StartAnimation(L"RotationAngleInDegrees", m_turn);
        body.StartAnimation(L"Scale", m_shrink);
        body.StartAnimation(L"Offset", m_moves[size_t(panel.way)]);
        place.Children().InsertAtTop(body);

        for (const float sign : {1.f, -1.f}) {
            const auto side = layer(body, m_steel, {w, thick}, m_metal);
            side.Offset({w / 2, h / 2 - sign * h / 2, 0});
            side.RotationAxis({1, 0, 0});
            side.RotationAngleInDegrees(90 * sign);
            side.AnchorPoint({0.5f, 0.5f});
        }
        for (const float sign : {1.f, -1.f}) {
            const auto side = layer(body, m_steel, {thick, h}, m_metal);
            side.Offset({w / 2 + sign * w / 2, h / 2, 0});
            side.RotationAxis({0, 1, 0});
            side.RotationAngleInDegrees(90 * sign);
            side.AnchorPoint({0.5f, 0.5f});
        }
        const auto front = m_scene.old.Brush().as<composition::CompositionSurfaceBrush>().Surface();
        for (const bool isBack : {false, true}) {
            // Only the part of the wallpaper that belongs to the panel
            const auto picture = m_compositor.CreateSurfaceBrush(isBack ? m_scene.wallpaper.Surface() : front);
            picture.Stretch(composition::CompositionStretch::None);
            picture.HorizontalAlignmentRatio(0);
            picture.VerticalAlignmentRatio(0);
            picture.Offset({float(-panel.x), float(-panel.y)});
            const auto face = sprite(m_scene, picture, {w, h});
            face.CenterPoint({w / 2, h / 2, 0});
            face.RotationAxis(axis);
            face.RotationAngleInDegrees(isBack ? 180.f : 0.f);
            face.Offset({0, 0, isBack ? -thick / 2 : thick / 2});
            layer(face, m_black, {w, h}, m_shade);
            layer(face, m_edge, {w, h}, m_rim);
            body.Children().InsertAtTop(face);
        }
    }

    const Scene &m_scene;
    const composition::Compositor &m_compositor;
    // The size of a pixel on a screen with 1080 lines
    const double m_unit;
    composition::ScalarKeyFrameAnimation m_turn{nullptr}, m_shade{nullptr}, m_metal{nullptr}, m_rim{nullptr},
        m_light{nullptr}, m_dark{nullptr};
    composition::Vector3KeyFrameAnimation m_shrink{nullptr};
    std::array<composition::Vector3KeyFrameAnimation, 4> m_moves{nullptr, nullptr, nullptr, nullptr};
    composition::CompositionColorBrush m_black{nullptr};
    composition::CompositionLinearGradientBrush m_steel{nullptr};
    std::array<composition::CompositionLinearGradientBrush, 2> m_glows{nullptr, nullptr};
    composition::CompositionNineGridBrush m_edge{nullptr}, m_line{nullptr};
};

void transform(const Scene &scene)
{
    Transform(scene).play();
}

// Drops fall on the old wallpaper and spread. The new wallpaper is refracted at their edges.
void drops(const Scene &scene)
{
    // The distance of each layer from the edge of the drop, relative to the height of the screen, and the strength of
    // its refraction. The first layer is a bright rim.
    struct Layer
    {
        double inset;
        double bend;
    };
    constexpr std::array<Layer, 7> LAYERS{
        {{0, 0}, {0.0014, 0.55}, {0.0069, 1}, {0.0124, 0.8}, {0.0179, 0.5}, {0.0234, 0.22}, {0.0289, 0}}};
    constexpr int FRAMES = 16;
    constexpr double ALL_LANDED = 0.55;
    const auto &compositor = scene.compositor;
    const auto linear = compositor.CreateLinearEasingFunction();
    const double whole = height(scene);

    const bool isWide = scene.size.width() >= scene.size.height();
    const int columns = isWide ? 5 : 3, rows = isWide ? 3 : 5;
    const double cellWidth = width(scene) / double(columns), cellHeight = whole / rows;
    QList<float2> places;
    for (int column = 0; column < columns; ++column) {
        for (int row = 0; row < rows; ++row)
            places.append({float((column + random(0, 1)) * cellWidth), float((row + random(0, 1)) * cellHeight)});
    }
    // The drop in the center comes first
    const float2 middle = places.takeAt(places.size() / 2);
    std::shuffle(places.begin(), places.end(), *QRandomGenerator::global());
    places.prepend(middle);

    // Large enough to cover the drop's cell wherever its center is
    const double radius = std::hypot(cellWidth, cellHeight);
    const auto light = compositor.CreateScalarKeyFrameAnimation();
    std::vector<composition::Vector2KeyFrameAnimation> edges, bends;
    for (size_t layer = 0; layer < LAYERS.size(); ++layer) {
        edges.push_back(compositor.CreateVector2KeyFrameAnimation());
        bends.push_back(compositor.CreateVector2KeyFrameAnimation());
    }
    for (int frame = 0; frame <= FRAMES; ++frame) {
        const double at = double(frame) / FRAMES;
        const double grown = radius * (1 - std::pow(1 - at, 1.7));
        const double calm = std::pow(1 - at, 1.2);
        light.InsertKeyFrame(float(at), float(0.22 * calm), linear);
        for (size_t layer = 0; layer < LAYERS.size(); ++layer) {
            const double size = std::max(0.0, grown - LAYERS[layer].inset * whole);
            const float edge = float(size / radius);
            const float bent = float(1
                                     + std::min(0.6, 0.016 * whole * LAYERS[layer].bend * calm / std::max(size, 1.0)));
            edges[layer].InsertKeyFrame(float(at), float2(edge, edge), linear);
            bends[layer].InsertKeyFrame(float(at), float2(bent, bent), linear);
        }
    }

    for (qsizetype index = 0; index < places.size(); ++index) {
        const float2 place = places[index];
        const double start = ALL_LANDED * std::pow(double(index) / double(places.size() - 1), 0.62);
        const auto setTimes = [&](const composition::KeyFrameAnimation &animation) {
            using winrt::Windows::Foundation::TimeSpan;
            animation.DelayTime(std::chrono::duration_cast<TimeSpan>(scene.duration * start));
            animation.Duration(std::chrono::duration_cast<TimeSpan>(scene.duration * (1 - start)));
        };
        setTimes(light);
        std::ranges::for_each(edges, setTimes);
        std::ranges::for_each(bends, setTimes);
        for (size_t layer = 0; layer < LAYERS.size(); ++layer) {
            const auto &edge = edges[layer];
            const auto ellipse = compositor.CreateEllipseGeometry();
            ellipse.Center(place);
            ellipse.Radius({float(radius), float(radius)});
            if (layer == 0) {
                const auto circle = compositor.CreateSpriteShape(ellipse);
                circle.StrokeBrush(compositor.CreateColorBrush(WHITE));
                circle.StrokeThickness(float(LAYERS[1].inset * whole));
                circle.IsStrokeNonScaling(true);
                circle.CenterPoint(place);
                circle.Scale({0, 0});
                circle.StartAnimation(L"Scale", edge);
                const auto rim = compositor.CreateShapeVisual();
                rim.Size({width(scene), height(scene)});
                rim.Shapes().Append(circle);
                rim.Opacity(0);
                rim.StartAnimation(L"Opacity", light);
                scene.monitor.Children().InsertAtTop(rim);
                continue;
            }
            const auto clip = compositor.CreateGeometricClip(ellipse);
            clip.CenterPoint(place);
            clip.Scale({0, 0});
            clip.StartAnimation(L"Scale", edge);
            const auto visual = reveal(scene);
            visual.Clip(clip);
            if (LAYERS[layer].bend > 0) {
                const auto brush = compositor.CreateSurfaceBrush(scene.wallpaper.Surface());
                brush.CenterPoint(place);
                brush.StartAnimation(L"Scale", bends[layer]);
                visual.Brush(brush);
            }
        }
    }
}

const QList<std::pair<QString, Effect>> EFFECTS{
    {u"circle"_s, circle}, {u"circle_top"_s, circleTop},  {u"diamond"_s, diamond}, {u"split"_s, split},
    {u"zoom"_s, zoom},     {u"hyperspeed"_s, hyperspeed}, {u"sweep"_s, sweep},     {u"drops"_s, drops},
    {u"dive"_s, dive},     {u"transform"_s, transform},
};

} // namespace

QStringList transition_effects::names()
{
    QStringList names;
    for (const auto &[name, effect] : EFFECTS)
        names.append(name);
    return names;
}

void transition_effects::play(const QString &name, const Scene &scene)
{
    const auto found = std::ranges::find(EFFECTS, name, &std::pair<QString, Effect>::first);
    if (found != EFFECTS.end())
        found->second(scene);
    else
        reveal(scene);
}
