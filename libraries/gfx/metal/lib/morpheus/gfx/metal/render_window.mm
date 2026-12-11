#include <morpheus/gfx/metal/render_window.hpp>

#import <Metal/MTLDevice.h>
#import <Metal/MTLPixelFormat.h>
#import <QuartzCore/CAMetalLayer.h>

#include <utility>

namespace morpheus::gfx::metal
{

namespace
{

[[nodiscard]] auto configureMetalLayer(gfx::macos::RenderWindow& window) -> conf::exp::expected<void, std::string>
{
    @autoreleasepool
    {
        // Validate Metal device availability before mutating the host view's layer.
        // Preserve attachment if the view already carries a CAMetalLayer with a device.
        auto* const existingLayer = static_cast<CAMetalLayer*>(window.getMetalLayer());
        bool const hasExistingDevice = existingLayer != nil && [existingLayer device] != nil;

        id<MTLDevice> acquiredDevice = nil;
        if (!hasExistingDevice)
        {
            acquiredDevice = MTLCreateSystemDefaultDevice();
            if (acquiredDevice == nil)
            {
                return conf::exp::unexpected(std::string{"Failed to acquire default Metal device"});
            }
        }

        auto layerResult = window.ensureMetalLayer();
        if (!layerResult)
        {
            [acquiredDevice release];
            return conf::exp::unexpected(std::move(layerResult).error());
        }

        auto* const metalLayer = static_cast<CAMetalLayer*>(layerResult.value());
        if (acquiredDevice != nil)
        {
            [metalLayer setDevice:acquiredDevice];
            [acquiredDevice release];
        }
        [metalLayer setPixelFormat:MTLPixelFormatBGRA8Unorm];
    }

    return {};
}

} // namespace

RenderWindow::RenderWindow(gfx::macos::RenderWindow&& window) noexcept
    : mWindow(std::move(window))
{}

auto RenderWindow::create(Config const& config) -> Expected
{
    auto windowResult = gfx::macos::RenderWindow::create(config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    if (auto layerResult = configureMetalLayer(windowResult.value()); !layerResult)
    {
        return conf::exp::unexpected(std::move(layerResult).error());
    }

    return Expected(RenderWindow(std::move(windowResult).value()));
}

auto RenderWindow::attach(WindowHandle const handle, Config const& config) -> Expected
{
    auto windowResult = gfx::macos::RenderWindow::attach(handle, config);
    if (!windowResult)
    {
        return conf::exp::unexpected(std::move(windowResult).error());
    }

    if (auto layerResult = configureMetalLayer(windowResult.value()); !layerResult)
    {
        return conf::exp::unexpected(std::move(layerResult).error());
    }

    return Expected(RenderWindow(std::move(windowResult).value()));
}

} // namespace morpheus::gfx::metal
