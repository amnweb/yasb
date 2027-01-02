#include "win/window/compositor.h"

#include "win/text.h"

#include <QDebug>
#include <QEventLoop>

#include <DispatcherQueue.h>
#include <d3d11.h>
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.System.h>

namespace composition = winrt::Windows::UI::Composition;
namespace interop = ABI::Windows::UI::Composition;

namespace {

winrt::Windows::System::DispatcherQueueController queueController{nullptr};
composition::Compositor shared{nullptr};

} // namespace

composition::Compositor win::compositor()
{
    if (shared)
        return shared;
    // The compositor needs a dispatcher queue on its thread
    if (!winrt::Windows::System::DispatcherQueue::GetForCurrentThread()) {
        const DispatcherQueueOptions options{sizeof options, DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE};
        winrt::check_hresult(CreateDispatcherQueueController(
            options,
            reinterpret_cast<ABI::Windows::System::IDispatcherQueueController **>(winrt::put_abi(queueController))));
    }
    shared = composition::Compositor();
    return shared;
}

composition::Desktop::DesktopWindowTarget win::createWindowTarget(HWND window, bool isTopmost)
{
    composition::Desktop::DesktopWindowTarget target{nullptr};
    winrt::check_hresult(compositor().as<interop::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
        window, isTopmost, reinterpret_cast<interop::Desktop::IDesktopWindowTarget **>(winrt::put_abi(target))));
    return target;
}

struct win::ImageSurfaces::Device
{
    composition::CompositionGraphicsDevice graphics{nullptr};
    // Uploads the pixels to the surface
    winrt::com_ptr<ID3D11DeviceContext> context;
};

win::ImageSurfaces::ImageSurfaces()
    : m_device(std::make_unique<Device>())
{
    winrt::com_ptr<ID3D11Device> direct3d;
    winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                           nullptr, 0, D3D11_SDK_VERSION, direct3d.put(), nullptr,
                                           m_device->context.put()));
    winrt::check_hresult(compositor().as<interop::ICompositorInterop>()->CreateGraphicsDevice(
        direct3d.get(), reinterpret_cast<interop::ICompositionGraphicsDevice **>(winrt::put_abi(m_device->graphics))));
}

win::ImageSurfaces::~ImageSurfaces()
{
    try {
        m_device->graphics.Close();
    } catch (const winrt::hresult_error &) {
        // Already destroyed together with the compositor
    }
}

composition::CompositionDrawingSurface win::ImageSurfaces::create(const QImage &image)
{
    using namespace winrt::Windows::Graphics::DirectX;
    const auto surface = m_device->graphics.CreateDrawingSurface({float(image.width()), float(image.height())},
                                                                 DirectXPixelFormat::B8G8R8A8UIntNormalized,
                                                                 DirectXAlphaMode::Ignore);
    const auto drawing = surface.as<interop::ICompositionDrawingSurfaceInterop>();
    winrt::com_ptr<ID3D11Texture2D> texture;
    POINT offset{};
    winrt::check_hresult(drawing->BeginDraw(nullptr, IID_PPV_ARGS(texture.put()), &offset));
    const D3D11_BOX box{
        UINT(offset.x), UINT(offset.y), 0, UINT(offset.x + image.width()), UINT(offset.y + image.height()), 1};
    m_device->context->UpdateSubresource(texture.get(), 0, &box, image.constBits(), UINT(image.bytesPerLine()), 0);
    winrt::check_hresult(drawing->EndDraw());
    return surface;
}

void win::shutdownCompositor()
{
    try {
        if (shared) {
            shared.Close();
            shared = nullptr;
        }
        if (queueController) {
            // The queue is shut down through messages of this thread, so process them while waiting
            const auto operation = queueController.ShutdownQueueAsync();
            QEventLoop loop;
            operation.Completed([&loop](const auto &, const auto &) {
                QMetaObject::invokeMethod(&loop, &QEventLoop::quit, Qt::QueuedConnection);
            });
            loop.exec();
            queueController = nullptr;
        }
    } catch (const winrt::hresult_error &error) {
        qCritical().noquote() << "Could not shut down the compositor:" << win::text(error.message());
    }
}
