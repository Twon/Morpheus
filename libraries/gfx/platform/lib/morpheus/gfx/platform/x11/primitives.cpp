#include <morpheus/gfx/platform/x11/monitor.hpp>
#include <morpheus/gfx/platform/x11/primitives.hpp>

#include <string>
#include <type_traits>
#include <vector>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrandr.h>

using namespace std::literals;

namespace morpheus::gfx::x11
{

static_assert(std::is_same_v<Display, ::Display>);
static_assert(std::is_same_v<Window, ::Window>);
static_assert(std::is_same_v<ScreenResources, ::XRRScreenResources>);

namespace detail
{
// LCOV_EXCL_START
void XCloseDisplayDispatch::operator()(Display* display)
{
    if (display)
    {
        XCloseDisplay(display);
    }
}

XDestroyWindowDispatch::XDestroyWindowDispatch(Display* display) noexcept
    : mDisplay(display)
{}

void XDestroyWindowDispatch::operator()(typename XDestroyWindowDispatch::pointer window)
{
    if (mDisplay && window)
    {
        XDestroyWindow(mDisplay, window);
    }
}

void XDestroyScreenResource::operator()(typename XDestroyScreenResource::pointer screenResource)
{
    if (screenResource)
    {
        XRRFreeScreenResources(screenResource);
    }
}
// LCOV_EXCL_STOP

} // namespace detail

// LCOV_EXCL_START
conf::exp::expected<DisplayPtr, std::string> makeDisplay()
{
    ::Display* display = XOpenDisplay(nullptr);
    if (!display)
    {
        return conf::exp::unexpected("Failed to create display!"s);
    }
    return DisplayPtr(display);
}

conf::exp::expected<std::tuple<DisplayPtr, WindowPtr>, std::string> makeWindow(DisplayPtr&& display, WindowConfig const& config)
{
    if (!display)
    {
        return conf::exp::unexpected("Display pointer is null!"s);
    }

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

    auto const rect = calculateWindowRect(config, targetMonitor);

    ::Window window = XCreateSimpleWindow(display.get(),
                                          DefaultRootWindow(display.get()),
                                          rect.x,
                                          rect.y,
                                          rect.width,
                                          rect.height,
                                          1,
                                          BlackPixel(display.get(), 0),
                                          WhitePixel(display.get(), 0));

    if (!window)
    {
        return conf::exp::unexpected("Failed to create window!"s);
    }

    XSizeHints sizeHints{};
    sizeHints.flags = USPosition | PPosition | USSize | PSize;
    sizeHints.x = rect.x;
    sizeHints.y = rect.y;
    sizeHints.width = rect.width;
    sizeHints.height = rect.height;
    XSetWMNormalHints(display.get(), window, &sizeHints);

    if (config.fullScreen)
    {
        Atom const wmState = XInternAtom(display.get(), "_NET_WM_STATE", False);
        Atom const wmFullscreen = XInternAtom(display.get(), "_NET_WM_STATE_FULLSCREEN", False);
        if (wmState != None && wmFullscreen != None)
        {
            XChangeProperty(display.get(), window, wmState, XA_ATOM, 32, PropModeReplace, reinterpret_cast<unsigned char const*>(&wmFullscreen), 1);
        }
    }

    if (config.visible)
    {
        XMapWindow(display.get(), window);
    }
    XMoveWindow(display.get(), window, rect.x, rect.y);

    WindowPtr windowPtr(window, detail::XDestroyWindowDispatch(display.get()));
    return std::tuple{std::move(display), std::move(windowPtr)};
}

conf::exp::expected<ScreenResourcePtr, std::string> makeScreenResource(Display* display, ::Window window)
{
    ::XRRScreenResources* resources = XRRGetScreenResources(display, window);
    if (!resources)
    {
        return conf::exp::unexpected("Failed to get screen resources!"s);
    }

    return ScreenResourcePtr(resources, detail::XDestroyScreenResource());
}
// LCOV_EXCL_STOP

} // namespace morpheus::gfx::x11
