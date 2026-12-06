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

auto RenderWindow::create(WindowHandle const handle, Config const& config) -> Expected
{
    auto windowResult = gfx::macos::RenderWindow::create(handle, config);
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
