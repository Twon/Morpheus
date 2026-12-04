#include <morpheus/core/base/exceptions.hpp>
#include <morpheus/gfx/platform/x11/monitor.hpp>
#include <morpheus/gfx/platform/x11/render_window.hpp>

#include <X11/Xlib.h>

#include <vector>

namespace morpheus::gfx::x11
{

namespace
{
/*
void test()
{
    Display	const xDisplay = XOpenDisplay(nullptr);
    if (!xDisplay)
        throwRuntimeException("Unable to connect to X server\n");

    auto xScreen = DefaultScreen(xDisplay);
    auto xRoot = RootWindow(xDisplay, xScreen);
    std::array<int, 10> const attributes =
    {
        GLX_RENDER_TYPE, GLX_RGBA_BIT,
        GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
        GLX_DOUBLEBUFFER, True,
        GLX_DOUBLEBUFFER, True,
        GLX_RED_SIZE,   8,
        GLX_GREEN_SIZE, 8,
        GLX_BLUE_SIZE,  8,
        GLX_ALPHA_SIZE, 8,
        GLX_DEPTH_SIZE, 16,
        None
    };

    int elements = 0;
    auto config = glXChooseFBConfig(xDisplay, xScreen, attributes.data(), &elements);
}
*/

} // namespace

// LCOV_EXCL_START
RenderWindow::RenderWindow(Config const& config, DisplayPtr&& display, WindowPtr&& window)
    : gfx::RenderWindow(config)
    , mDisplay(std::move(display))
    , mWindow(std::move(window))
{
    // Set the window name
    XStoreName(mDisplay.get(), mWindow.get(), config.windowName.c_str());
}

conf::exp::expected<RenderWindow, std::string> RenderWindow::create(RenderWindow::Config const& config)
{
    std::vector<Monitor> monitors;
    for (auto const& monitor : enumerateMonitors())
    {
        monitors.push_back(monitor);
    }

    auto const targetMonitor = resolveMonitor(config.monitor, monitors);
    if (config.monitor.has_value() && !targetMonitor.has_value())
    {
        return conf::exp::unexpected("Requested monitor '" + config.monitor->name() + "' was not found!");
    }

    Config resolvedConfig = config;
    resolvedConfig.monitor = targetMonitor;

    return makeDisplay().and_then(
        [&](DisplayPtr&& display)
        {
            return makeWindow(std::move(display), resolvedConfig)
                .and_then(
                    [&](std::tuple<DisplayPtr, WindowPtr>&& resources) -> conf::exp::expected<RenderWindow, std::string>
                    {
                        auto&& [displayPtr, windowPtr] = std::move(resources);
                        return conf::exp::expected<RenderWindow, std::string>(RenderWindow(resolvedConfig, std::move(displayPtr), std::move(windowPtr)));
                    });
        });
}
// LCOV_EXCL_STOP

} // namespace morpheus::gfx::x11
