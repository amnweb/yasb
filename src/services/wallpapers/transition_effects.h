#pragma once

#include <QSize>
#include <QStringList>

#include <winrt/Windows.UI.Composition.h>

// The transitions between two wallpapers. The animations are played by the compositor of Windows.
namespace transition_effects {

namespace composition = winrt::Windows::UI::Composition;

struct Scene
{
    composition::Compositor compositor;
    // A container for one monitor with the old wallpaper. The effect adds the new wallpaper, which covers the old one
    // at the end.
    composition::ContainerVisual monitor;
    composition::SpriteVisual old;
    composition::CompositionSurfaceBrush wallpaper;
    QSize size;
    winrt::Windows::Foundation::TimeSpan duration;
};

// circle, circle_top, diamond, split, zoom, hyperspeed, sweep, drops, dive and transform
QStringList names();
// If there is no effect with this name, the new wallpaper is shown immediately
void play(const QString &name, const Scene &scene);

} // namespace transition_effects
