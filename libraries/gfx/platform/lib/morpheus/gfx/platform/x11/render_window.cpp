#include <morpheus/core/base/exceptions.hpp>
#include <morpheus/gfx/platform/x11/render_window.hpp>

#include <X11/Xlib.h>

#include <algorithm>
#include <limits>

namespace morpheus::gfx::x11
{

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
    auto const monitors = gfx::enumerateMonitors();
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

bool RenderWindow::visible() const noexcept
{
    if (!mDisplay || mWindow.get() == 0)
    {
        return false;
    }

    XWindowAttributes attrs{};
    if (XGetWindowAttributes(mDisplay.get(), mWindow.get(), &attrs) == 0)
    {
        return false;
    }
    return attrs.map_state == IsViewable;
}

bool RenderWindow::hasFocus() const noexcept
{
    if (!mDisplay || mWindow.get() == 0)
    {
        return false;
    }

    ::Window focusWindow = None;
    int revertTo = RevertToNone;
    XGetInputFocus(mDisplay.get(), &focusWindow, &revertTo);
    return focusWindow == mWindow.get();
}

void RenderWindow::show()
{
    if (!mDisplay || mWindow.get() == 0)
    {
        return;
    }

    XMapRaised(mDisplay.get(), mWindow.get());
    XFlush(mDisplay.get());
}

void RenderWindow::resize()
{
    if (!mDisplay || mWindow.get() == 0)
    {
        return;
    }

    XWindowAttributes attrs{};
    if (XGetWindowAttributes(mDisplay.get(), mWindow.get(), &attrs) == 0)
    {
        return;
    }

    auto const maxCoord = static_cast<int>(std::numeric_limits<std::uint16_t>::max());
    mStartX = static_cast<std::uint16_t>(std::clamp(attrs.x, 0, maxCoord));
    mStartY = static_cast<std::uint16_t>(std::clamp(attrs.y, 0, maxCoord));
    mWidth = static_cast<std::uint16_t>(std::clamp(attrs.width, 0, maxCoord));
    mHeight = static_cast<std::uint16_t>(std::clamp(attrs.height, 0, maxCoord));
}

void RenderWindow::run()
{
    if (!mDisplay || mWindow.get() == 0)
    {
        return;
    }

    Atom const wmDeleteWindow = XInternAtom(mDisplay.get(), "WM_DELETE_WINDOW", False);
    XEvent event{};
    while (XNextEvent(mDisplay.get(), &event) == 0)
    {
        if (event.type == DestroyNotify)
        {
            break;
        }
        if (event.type == ClientMessage && static_cast<Atom>(event.xclient.data.l[0]) == wmDeleteWindow)
        {
            break;
        }
        if (event.type == ConfigureNotify)
        {
            resize();
        }
    }
}
// LCOV_EXCL_STOP

} // namespace morpheus::gfx::x11
