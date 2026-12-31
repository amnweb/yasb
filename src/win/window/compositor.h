#pragma once

#include "win/windows.h"

#include <QImage>

#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.h>

#include <memory>

// The compositor of Windows, for windows that YASB draws without Qt. Windows plays the animations, so they continue
// while YASB is busy. These functions throw winrt::hresult_error and must be called on the GUI thread.
namespace win {

// Returns the compositor shared by all windows
winrt::Windows::UI::Composition::Compositor compositor();

// Creates a target that shows visuals in a window, above or below its child windows
winrt::Windows::UI::Composition::Desktop::DesktopWindowTarget createWindowTarget(HWND window, bool isTopmost);

// Converts images to surfaces for brushes. It has its own Direct3D device, which uses about 100 MB and 30 threads, so
// only keep this object while its surfaces are visible.
class ImageSurfaces
{
public:
    ImageSurfaces();
    ~ImageSurfaces();
    Q_DISABLE_COPY_MOVE(ImageSurfaces)

    // The format of the image must be Format_RGB32
    winrt::Windows::UI::Composition::CompositionDrawingSurface create(const QImage &image);

private:
    struct Device;

    std::unique_ptr<Device> m_device;
};

// Must be called after all windows with visuals have been destroyed
void shutdownCompositor();

} // namespace win
