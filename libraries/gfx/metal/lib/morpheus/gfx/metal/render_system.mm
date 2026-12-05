#include <morpheus/gfx/metal/render_system.hpp>

#import <Metal/MTLDevice.h>
#import <Metal/MTLPixelFormat.h>
#import <QuartzCore/CAMetalLayer.h>

#include <utility>

namespace morpheus::gfx::metal
{

auto RenderSystem::attachMetalLayer(Window& window) -> conf::exp::expected<Window::MetalLayerHandle, std::string>
{
    auto layerResult = window.ensureMetalLayer();
    if (!layerResult)
    {
        return conf::exp::unexpected(std::move(layerResult).error());
    }

    @autoreleasepool
    {
        auto* const metalLayer = static_cast<CAMetalLayer*>(layerResult.value());
        if ([metalLayer device] == nil)
        {
            if (id<MTLDevice> const device = MTLCreateSystemDefaultDevice(); device != nil)
            {
                [metalLayer setDevice:device];
                [device release];
            }
        }
        [metalLayer setPixelFormat:MTLPixelFormatBGRA8Unorm];
    }

    return layerResult;
}

} // namespace morpheus::gfx::metal
