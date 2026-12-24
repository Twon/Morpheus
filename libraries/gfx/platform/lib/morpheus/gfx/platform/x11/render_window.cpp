#include <morpheus/core/base/exceptions.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/platform/x11/render_window.hpp>

#include <X11/Xlib.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <tuple>
#include <utility>

namespace morpheus::gfx::x11
{

namespace
{

[[nodiscard]] auto resolveExternalConfig(::Display* const display, ::Window const window, RenderWindow::Config const& config, XWindowAttributes const& attrs)
    -> RenderWindow::Config
{
    RenderWindow::Config resolvedConfig = config;
    auto const maxCoord = static_cast<int>(std::numeric_limits<std::uint16_t>::max());

    if (attrs.width > 0 && attrs.height > 0)
    {
        resolvedConfig.width = static_cast<std::uint16_t>(std::clamp(attrs.width, 0, maxCoord));
        resolvedConfig.height = static_cast<std::uint16_t>(std::clamp(attrs.height, 0, maxCoord));
    }
    resolvedConfig.startX = static_cast<std::uint16_t>(std::clamp(attrs.x, 0, maxCoord));
    resolvedConfig.startY = static_cast<std::uint16_t>(std::clamp(attrs.y, 0, maxCoord));
    resolvedConfig.visible = (attrs.map_state == IsViewable);

    char* rawTitle = nullptr;
    if (XFetchName(display, window, &rawTitle) != 0)
    {
        XFreePtr<char> const fetchedTitle(rawTitle);
        if (fetchedTitle && fetchedTitle.get()[0] != '\0')
        {
            resolvedConfig.windowName = fetchedTitle.get();
        }
    }

    auto const monitors = gfx::enumerateMonitors();
    if (!monitors.empty())
    {
        ::Window const rootWindow = (attrs.root != static_cast<::Window>(None)) ? attrs.root : DefaultRootWindow(display);
        int rootX = attrs.x;
        int rootY = attrs.y;
        ::Window child = None;
        XTranslateCoordinates(display, window, rootWindow, -attrs.border_width, -attrs.border_width, &rootX, &rootY, &child);

        for (auto const& monitor : monitors)
        {
            auto const monLeft = monitor.startX();
            auto const monTop = monitor.startY();
            auto const monRight = monLeft + static_cast<Monitor::PixelDiff>(monitor.width());
            auto const monBottom = monTop + static_cast<Monitor::PixelDiff>(monitor.height());
            if (rootX >= monLeft && rootX < monRight && rootY >= monTop && rootY < monBottom)
            {
                resolvedConfig.monitor = monitor;
                break;
            }
        }
        if (!resolvedConfig.monitor.has_value())
        {
            resolvedConfig.monitor = resolveMonitor(config.monitor, monitors);
        }
        if (resolvedConfig.monitor.has_value())
        {
            auto const& selected = *resolvedConfig.monitor;
            resolvedConfig.startX = static_cast<std::uint16_t>(std::clamp(rootX - static_cast<int>(selected.startX()), 0, maxCoord));
            resolvedConfig.startY = static_cast<std::uint16_t>(std::clamp(rootY - static_cast<int>(selected.startY()), 0, maxCoord));
        }
    }

    return resolvedConfig;
}
// LCOV_EXCL_STOP

} // namespace

// LCOV_EXCL_START
RenderWindow::RenderWindow(Config const& config, DisplayPtr&& display, WindowPtr&& window)
    : RenderWindow(config, std::move(display), ColormapPtr{}, std::move(window))
{}

RenderWindow::RenderWindow(Config const& config, DisplayPtr&& display, ColormapPtr&& colormap, WindowPtr&& window)
    : gfx::RenderWindow(config)
    , mDisplay(display.get())
    , mWindowHandle(window.get())
    , mOwnedDisplay(std::move(display))
    , mOwnedColormap(std::move(colormap))
    , mOwnedWindow(std::move(window))
{
    // Set the window name
    XStoreName(mDisplay, mWindowHandle, config.windowName.c_str());
}

RenderWindow::RenderWindow(Config const& config, DisplayPtr&& display, WindowHandle const window)
    : gfx::RenderWindow(config)
    , mDisplay(display.get())
    , mWindowHandle(window)
    , mOwnedDisplay(std::move(display))
{}

RenderWindow::RenderWindow(Config const& config, Display* const display, WindowHandle const window)
    : gfx::RenderWindow(config)
    , mDisplay(display)
    , mWindowHandle(window)
{}

RenderWindow::RenderWindow(RenderWindow&& rhs) noexcept
    : gfx::RenderWindow(std::move(rhs))
    , mDisplay(std::exchange(rhs.mDisplay, nullptr))
    , mWindowHandle(std::exchange(rhs.mWindowHandle, WindowHandle{}))
    , mOwnedDisplay(std::move(rhs.mOwnedDisplay))
    , mOwnedColormap(std::move(rhs.mOwnedColormap))
    , mOwnedWindow(std::move(rhs.mOwnedWindow))
{}

RenderWindow& RenderWindow::operator=(RenderWindow&& rhs) noexcept
{
    if (this != &rhs)
    {
        bool const rhsBorrowsOurWindow =
            mOwnedWindow.allocated() && !rhs.mOwnedWindow.allocated() && rhs.mDisplay == mDisplay && rhs.mWindowHandle == mOwnedWindow.get();
        bool const rhsBorrowsOurDisplay = static_cast<bool>(mOwnedDisplay) && !static_cast<bool>(rhs.mOwnedDisplay) && rhs.mDisplay == mOwnedDisplay.get();

        // Destroy the existing owned X11 window and colormap while their display connection is still open,
        // preserving ownership if rhs is a non-owning wrapper referencing the same handles.
        if (!rhsBorrowsOurWindow)
        {
            mOwnedWindow.reset();
            mOwnedColormap.reset();
        }
        if (!rhsBorrowsOurDisplay)
        {
            mOwnedDisplay.reset();
            mOwnedDisplay = std::move(rhs.mOwnedDisplay);
        }
        if (!rhsBorrowsOurWindow)
        {
            mOwnedColormap = std::move(rhs.mOwnedColormap);
            mOwnedWindow = std::move(rhs.mOwnedWindow);
        }

        gfx::RenderWindow::operator=(std::move(rhs));
        mDisplay = std::exchange(rhs.mDisplay, nullptr);
        mWindowHandle = std::exchange(rhs.mWindowHandle, WindowHandle{});
    }
    return *this;
}

auto RenderWindow::create(RenderWindow::Config const& config) -> Expected
{
    return makeDisplay().and_then(
        [&](DisplayPtr&& display) -> Expected
        {
            auto const monitors = gfx::enumerateMonitors();
            auto const targetMonitor = resolveMonitor(config.monitor, monitors);
            if (config.monitor.has_value() && !targetMonitor.has_value())
            {
                return conf::exp::unexpected(conf::fmt::format("Requested monitor '{}' was not found!", config.monitor->name()));
            }

            Config resolvedConfig = config;
            resolvedConfig.monitor = targetMonitor;

            return makeWindow(std::move(display), resolvedConfig)
                .and_then(
                    [&](std::tuple<DisplayPtr, WindowPtr>&& resources) -> Expected
                    {
                        auto&& [displayPtr, windowPtr] = std::move(resources);
                        return Expected(RenderWindow(resolvedConfig, std::move(displayPtr), std::move(windowPtr)));
                    });
        });
}

auto RenderWindow::create(DisplayPtr&& display, RenderWindow::Config const& config, int const screen, VisualID const visualId) -> Expected
{
    if (!display)
    {
        return conf::exp::unexpected(std::string{"Display pointer is null!"});
    }

    auto const monitors = gfx::enumerateMonitors();
    auto const targetMonitor = resolveMonitor(config.monitor, monitors);
    if (config.monitor.has_value() && !targetMonitor.has_value())
    {
        return conf::exp::unexpected(conf::fmt::format("Requested monitor '{}' was not found!", config.monitor->name()));
    }

    Config resolvedConfig = config;
    resolvedConfig.monitor = targetMonitor;

    return makeWindow(std::move(display), resolvedConfig, screen, visualId)
        .and_then(
            [&](std::tuple<DisplayPtr, ColormapPtr, WindowPtr>&& resources) -> Expected
            {
                auto&& [displayPtr, colormapPtr, windowPtr] = std::move(resources);
                return Expected(RenderWindow(resolvedConfig, std::move(displayPtr), std::move(colormapPtr), std::move(windowPtr)));
            });
}

auto RenderWindow::attach(WindowHandle const window, Config const& config) -> Expected
{
    if (window == WindowHandle{})
    {
        return conf::exp::unexpected(std::string{"Failed to wrap X11 window handle: X11 window handle is invalid"});
    }

    return makeDisplay().and_then(
        [&](DisplayPtr&& display) -> Expected
        {
            XWindowAttributes attrs{};
            {
                ScopedXErrorHandler errorHandler(display.get());
                // Subscribe this Morpheus-owned display connection to StructureNotifyMask before snapshotting
                // attributes so WindowLoop receives DestroyNotify/ConfigureNotify without missing a resize race.
                XSelectInput(display.get(), window, StructureNotifyMask);
                if (errorHandler.syncAndCheck())
                {
                    return conf::exp::unexpected(
                        conf::fmt::format("Failed to wrap X11 window handle: {}", errorHandler.describeOrDefault("XSelectInput failed")));
                }
                if (XGetWindowAttributes(display.get(), window, &attrs) == 0 || errorHandler.syncAndCheck())
                {
                    // LCOV_EXCL_START
                    return conf::exp::unexpected(
                        conf::fmt::format("Failed to wrap X11 window handle: {}", errorHandler.describeOrDefault("XGetWindowAttributes failed")));
                    // LCOV_EXCL_STOP
                }
                // Subscribe this Morpheus-owned display connection to StructureNotifyMask so WindowLoop
                // receives DestroyNotify/ConfigureNotify when the host destroys or resizes the window.
                XSelectInput(display.get(), window, StructureNotifyMask);
                if (errorHandler.syncAndCheck())
                {
                    return conf::exp::unexpected(
                        conf::fmt::format("Failed to wrap X11 window handle: {}", errorHandler.describeOrDefault("XSelectInput failed")));
                }
            }

            Config const resolvedConfig = resolveExternalConfig(display.get(), window, config, attrs);
            return Expected(RenderWindow(resolvedConfig, std::move(display), window));
        });
}

auto RenderWindow::attach(Display* const display, WindowHandle const window, Config const& config) -> Expected
{
    if (display == nullptr)
    {
        return conf::exp::unexpected(std::string{"Failed to wrap X11 window handle: X11 display is null"});
    }
    if (window == WindowHandle{})
    {
        return conf::exp::unexpected(std::string{"Failed to wrap X11 window handle: X11 window handle is invalid"});
    }

    XWindowAttributes attrs{};
    {
        ScopedXErrorHandler errorHandler(display);
        if (XGetWindowAttributes(display, window, &attrs) == 0 || errorHandler.syncAndCheck())
        {
            return conf::exp::unexpected(
                conf::fmt::format("Failed to wrap X11 window handle: {}", errorHandler.describeOrDefault("XGetWindowAttributes failed")));
        }
    }

    Config const resolvedConfig = resolveExternalConfig(display, window, config, attrs);
    return Expected(RenderWindow(resolvedConfig, display, window));
}

bool RenderWindow::visible() const noexcept
{
    if (!hasValidNativeWindow())
    {
        return false;
    }

    XWindowAttributes attrs{};
    if (XGetWindowAttributes(mDisplay, mWindowHandle, &attrs) == 0)
    {
        return false;
    }
    return attrs.map_state == IsViewable;
}

bool RenderWindow::hasFocus() const noexcept
{
    if (!hasValidNativeWindow())
    {
        return false;
    }

    ::Window focusWindow = None;
    int revertTo = RevertToNone;
    XGetInputFocus(mDisplay, &focusWindow, &revertTo);
    return focusWindow == mWindowHandle;
}

void RenderWindow::show()
{
    if (!hasValidNativeWindow())
    {
        return;
    }

    XMapRaised(mDisplay, mWindowHandle);
    XFlush(mDisplay);
}

void RenderWindow::resize()
{
    if (!hasValidNativeWindow())
    {
        return;
    }

    XWindowAttributes attrs{};
    if (XGetWindowAttributes(mDisplay, mWindowHandle, &attrs) == 0)
    {
        return;
    }

    auto const maxCoord = static_cast<int>(std::numeric_limits<std::uint16_t>::max());
    int startX = attrs.x;
    int startY = attrs.y;
    if (monitor().has_value())
    {
        ::Window const rootWindow = (attrs.root != static_cast<::Window>(None)) ? attrs.root : DefaultRootWindow(mDisplay);
        int rootX = attrs.x;
        int rootY = attrs.y;
        ::Window child = None;
        if (XTranslateCoordinates(mDisplay, mWindowHandle, rootWindow, -attrs.border_width, -attrs.border_width, &rootX, &rootY, &child) != 0)
        {
            startX = rootX - static_cast<int>(monitor()->startX());
            startY = rootY - static_cast<int>(monitor()->startY());
        }
    }
    mStartX = static_cast<std::uint16_t>(std::clamp(startX, 0, maxCoord));
    mStartY = static_cast<std::uint16_t>(std::clamp(startY, 0, maxCoord));
    mWidth = static_cast<std::uint16_t>(std::clamp(attrs.width, 0, maxCoord));
    mHeight = static_cast<std::uint16_t>(std::clamp(attrs.height, 0, maxCoord));
}

void RenderWindow::close() noexcept
{
    if (!mOwnedWindow.allocated())
    {
        return;
    }

    mWindowHandle = WindowHandle{};
    {
        // Guard against BadWindow if the native X11 window was already destroyed externally
        // before this close request was dispatched; ~ScopedXErrorHandler also syncs mDisplay.
        ScopedXErrorHandler const errorHandler(mDisplay);
        mOwnedWindow.reset();
    }
}

void RenderWindow::onNativeWindowDestroyed() noexcept
{
    if (!mOwnedWindow.allocated())
    {
        return;
    }

    mWindowHandle = WindowHandle{};
    mOwnedWindow.release();
}

} // namespace morpheus::gfx::x11
