#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/platform/x11/primitives.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrandr.h>

using namespace std::literals;

namespace morpheus::gfx::x11
{

static_assert(std::is_same_v<Display, ::Display>);
static_assert(std::is_same_v<Window, ::Window>);
static_assert(std::is_same_v<Colormap, ::Colormap>);
static_assert(std::is_same_v<VisualID, ::VisualID>);
static_assert(std::is_same_v<RROutput, ::RROutput>);
static_assert(std::is_same_v<RRCrtc, ::RRCrtc>);
static_assert(std::is_same_v<ScreenResources, ::XRRScreenResources>);
static_assert(std::is_same_v<OutputInfo, ::XRROutputInfo>);
static_assert(std::is_same_v<CrtcInfo, ::XRRCrtcInfo>);

namespace
{

constexpr std::size_t kErrorTextBufferSize = 256u;
constexpr std::size_t kMaxErrorHandlerDepth = 16u;
constexpr std::uint32_t kErrorOccurredBit = 1u << 31u;
constexpr std::uint32_t kErrorCodeShift = 16u;
constexpr std::uint32_t kRequestCodeShift = 8u;
constexpr std::uint32_t kByteMask = 0xFFu;

struct ErrorFrame
{
    std::atomic<bool> active{false};
    std::atomic<::Display*> targetDisplay{nullptr};
    std::atomic<unsigned long> startSerial{0ul};
    std::atomic<std::uint64_t> sequence{0u};
    std::atomic<std::uint32_t> capturedError{0u};
};

// LCOV_EXCL_START
std::mutex gXErrorHandlerMutex{};
std::array<ErrorFrame, kMaxErrorHandlerDepth> gErrorFrames{};
std::size_t gActiveErrorHandlerCount{0u};
std::uint64_t gNextErrorFrameSequence{0u};
std::atomic<XErrorHandler> gPreviousXErrorHandler{nullptr};

[[nodiscard]] constexpr auto isSerialAtOrAfter(unsigned long const eventSerial, unsigned long const startSerial) noexcept -> bool
{
    return static_cast<long>(eventSerial - startSerial) >= 0;
}

auto handleX11Error(::Display* const display, ::XErrorEvent* const event) noexcept -> int
{
    ErrorFrame* bestFrame = nullptr;
    std::uint64_t bestSequence = 0u;

    for (auto& frame : gErrorFrames)
    {
        if (!frame.active.load(std::memory_order_acquire))
        {
            continue;
        }
        ::Display const* const targetDisplay = frame.targetDisplay.load(std::memory_order_acquire);
        auto const startSerial = frame.startSerial.load(std::memory_order_acquire);
        auto const sequence = frame.sequence.load(std::memory_order_acquire);

        bool const matchesDisplay = targetDisplay != nullptr && display == targetDisplay;
        bool const matchesSerial = event != nullptr && isSerialAtOrAfter(event->serial, startSerial);
        if (matchesDisplay && matchesSerial && sequence > bestSequence)
        {
            bestFrame = &frame;
            bestSequence = sequence;
        }
    }

    if (bestFrame != nullptr)
    {
        std::uint32_t const packed = kErrorOccurredBit | (static_cast<std::uint32_t>(event->error_code) << kErrorCodeShift) |
                                     (static_cast<std::uint32_t>(event->request_code) << kRequestCodeShift) | static_cast<std::uint32_t>(event->minor_code);
        std::uint32_t expected = 0u;
        bestFrame->capturedError.compare_exchange_strong(expected, packed, std::memory_order_acq_rel);
        return 0;
    }

    if (auto const previous = gPreviousXErrorHandler.load(std::memory_order_acquire); previous != nullptr)
    {
        return previous(display, event);
    }
    return 0;
}

void configureCreatedWindow(::Display* const display, ::Window const window, WindowConfig const& config, WindowRect const& rect)
{
    XSelectInput(display, window, StructureNotifyMask);

    Atom wmDeleteWindow = XInternAtom(display, "WM_DELETE_WINDOW", False);
    if (wmDeleteWindow != None)
    {
        XSetWMProtocols(display, window, &wmDeleteWindow, 1);
    }

    XSizeHints sizeHints{};
    sizeHints.flags = USPosition | PPosition | USSize | PSize;
    sizeHints.x = rect.x;
    sizeHints.y = rect.y;
    sizeHints.width = rect.width;
    sizeHints.height = rect.height;
    XSetWMNormalHints(display, window, &sizeHints);

    if (config.fullScreen)
    {
        Atom const wmState = XInternAtom(display, "_NET_WM_STATE", False);
        Atom const wmFullscreen = XInternAtom(display, "_NET_WM_STATE_FULLSCREEN", False);
        if (wmState != None && wmFullscreen != None)
        {
            XChangeProperty(display, window, wmState, XA_ATOM, 32, PropModeReplace, reinterpret_cast<unsigned char const*>(&wmFullscreen), 1);
        }
    }

    if (config.visible)
    {
        XMapWindow(display, window);
    }
    XMoveWindow(display, window, rect.x, rect.y);
}
// LCOV_EXCL_STOP

} // namespace

namespace detail
{
// LCOV_EXCL_START
void XCloseDisplayDispatch::operator()(Display* display) noexcept
{
    if (display)
    {
        XCloseDisplay(display);
    }
}

XDestroyWindowDispatch::XDestroyWindowDispatch(Display* display) noexcept
    : mDisplay(display)
{}

void XDestroyWindowDispatch::operator()(typename XDestroyWindowDispatch::pointer window) noexcept
{
    if (mDisplay && window)
    {
        XDestroyWindow(mDisplay, window);
    }
}

XFreeColormapDispatch::XFreeColormapDispatch(Display* display) noexcept
    : mDisplay(display)
{}

void XFreeColormapDispatch::operator()(typename XFreeColormapDispatch::pointer colormap) noexcept
{
    if (mDisplay && colormap)
    {
        XFreeColormap(mDisplay, colormap);
    }
}

void XDestroyScreenResource::operator()(typename XDestroyScreenResource::pointer screenResource) noexcept
{
    if (screenResource)
    {
        XRRFreeScreenResources(screenResource);
    }
}

void XFreeOutputInfoDispatch::operator()(typename XFreeOutputInfoDispatch::pointer outputInfo) noexcept
{
    if (outputInfo)
    {
        XRRFreeOutputInfo(outputInfo);
    }
}

void XFreeCrtcInfoDispatch::operator()(typename XFreeCrtcInfoDispatch::pointer crtcInfo) noexcept
{
    if (crtcInfo)
    {
        XRRFreeCrtcInfo(crtcInfo);
    }
}

void XFreeDeleter::operator()(void* const ptr) const noexcept
{
    if (ptr != nullptr)
    {
        XFree(ptr);
    }
}
// LCOV_EXCL_STOP

} // namespace detail

// LCOV_EXCL_START
ScopedXErrorHandler::ScopedXErrorHandler(Display* const display) noexcept
    : mDisplay(display)
    , mSlot(kMaxErrorHandlerDepth)
{
    unsigned long const startSerial = display != nullptr ? NextRequest(display) : 0ul;
    std::scoped_lock const lock(gXErrorHandlerMutex);
    for (std::size_t index = 0u; index < kMaxErrorHandlerDepth; ++index)
    {
        if (!gErrorFrames[index].active.load(std::memory_order_relaxed))
        {
            mSlot = index;
            break;
        }
    }

    if (mSlot < kMaxErrorHandlerDepth)
    {
        auto& frame = gErrorFrames[mSlot];
        frame.capturedError.store(0u, std::memory_order_relaxed);
        frame.startSerial.store(startSerial, std::memory_order_relaxed);
        frame.sequence.store(++gNextErrorFrameSequence, std::memory_order_relaxed);
        frame.targetDisplay.store(display, std::memory_order_relaxed);
        frame.active.store(true, std::memory_order_release);

        if (gActiveErrorHandlerCount == 0u)
        {
            auto const previous = XSetErrorHandler(&handleX11Error);
            gPreviousXErrorHandler.store(previous, std::memory_order_release);
        }
        ++gActiveErrorHandlerCount;
    }
}

ScopedXErrorHandler::~ScopedXErrorHandler() noexcept
{
    if (mDisplay != nullptr)
    {
        XSync(mDisplay, False);
    }

    std::scoped_lock const lock(gXErrorHandlerMutex);
    if (mSlot < kMaxErrorHandlerDepth)
    {
        auto& frame = gErrorFrames[mSlot];
        frame.active.store(false, std::memory_order_release);
        frame.targetDisplay.store(nullptr, std::memory_order_release);
        --gActiveErrorHandlerCount;
        if (gActiveErrorHandlerCount == 0u)
        {
            auto const previous = gPreviousXErrorHandler.exchange(nullptr, std::memory_order_acq_rel);
            XSetErrorHandler(previous);
        }
    }
}

auto ScopedXErrorHandler::syncAndCheck() noexcept -> bool
{
    if (mDisplay != nullptr)
    {
        XSync(mDisplay, False);
    }
    if (mSlot >= kMaxErrorHandlerDepth)
    {
        return false;
    }
    return (gErrorFrames[mSlot].capturedError.load(std::memory_order_acquire) & kErrorOccurredBit) != 0u;
}

auto ScopedXErrorHandler::describeOrDefault(std::string_view const fallback) const -> std::string
{
    if (mSlot >= kMaxErrorHandlerDepth)
    {
        return std::string{fallback};
    }

    auto const captured = gErrorFrames[mSlot].capturedError.load(std::memory_order_acquire);
    if ((captured & kErrorOccurredBit) == 0u)
    {
        return std::string{fallback};
    }

    auto const errorCode = static_cast<unsigned int>((captured >> kErrorCodeShift) & kByteMask);
    auto const requestCode = static_cast<unsigned int>((captured >> kRequestCodeShift) & kByteMask);
    auto const minorCode = static_cast<unsigned int>(captured & kByteMask);

    std::array<char, kErrorTextBufferSize> buffer{};
    if (mDisplay != nullptr)
    {
        XGetErrorText(mDisplay, static_cast<int>(errorCode), buffer.data(), static_cast<int>(buffer.size()));
    }
    return conf::fmt::format(
        "X11 error {} (request {}, minor {}): {}", errorCode, requestCode, minorCode, buffer.front() != '\0' ? buffer.data() : "Unknown X11 error");
}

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

    auto const monitors = gfx::enumerateMonitors();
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

    configureCreatedWindow(display.get(), window, config, rect);

    WindowPtr windowPtr(window, detail::XDestroyWindowDispatch(display.get()));
    return std::tuple{std::move(display), std::move(windowPtr)};
}

conf::exp::expected<std::tuple<DisplayPtr, ColormapPtr, WindowPtr>, std::string>
makeWindow(DisplayPtr&& display, WindowConfig const& config, int const screen, VisualID const visualId)
{
    if (!display)
    {
        return conf::exp::unexpected("Display pointer is null!"s);
    }

    auto const monitors = gfx::enumerateMonitors();
    auto const targetMonitor = resolveMonitor(config.monitor, monitors);
    if (config.monitor.has_value() && !targetMonitor.has_value())
    {
        return conf::exp::unexpected("Requested monitor '" + config.monitor->name() + "' was not found!");
    }

    XVisualInfo visualTemplate{};
    visualTemplate.screen = screen;
    visualTemplate.visualid = visualId;
    int visualCount = 0;
    XFreePtr<XVisualInfo> const visualInfo(XGetVisualInfo(display.get(), VisualIDMask | VisualScreenMask, &visualTemplate, &visualCount));
    if (!visualInfo || visualCount <= 0 || visualInfo->visual == nullptr)
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to resolve X11 visual 0x{:x} on screen {}", static_cast<unsigned long>(visualId), screen));
    }

    auto const rect = calculateWindowRect(config, targetMonitor);
    ::Window const rootWindow = RootWindow(display.get(), visualInfo->screen);

    ::Colormap rawColormap = None;
    {
        ScopedXErrorHandler errorHandler(display.get());
        rawColormap = XCreateColormap(display.get(), rootWindow, visualInfo->visual, AllocNone);
        if (rawColormap == None || errorHandler.syncAndCheck())
        {
            if (rawColormap != None)
            {
                XFreeColormap(display.get(), rawColormap);
            }
            return conf::exp::unexpected(conf::fmt::format("Failed to create X11 colormap: {}", errorHandler.describeOrDefault("XCreateColormap failed")));
        }
    }
    ColormapPtr colormapPtr(rawColormap, detail::XFreeColormapDispatch(display.get()));

    XSetWindowAttributes windowAttrs{};
    windowAttrs.colormap = colormapPtr.get();
    windowAttrs.border_pixel = 0ul;
    windowAttrs.background_pixel = 0ul;
    unsigned long const valueMask = CWColormap | CWBorderPixel | CWBackPixel;

    ::Window window = None;
    {
        ScopedXErrorHandler errorHandler(display.get());
        window = XCreateWindow(display.get(),
                               rootWindow,
                               rect.x,
                               rect.y,
                               rect.width,
                               rect.height,
                               0u,
                               visualInfo->depth,
                               InputOutput,
                               visualInfo->visual,
                               valueMask,
                               &windowAttrs);
        if (window == None || errorHandler.syncAndCheck())
        {
            if (window != None)
            {
                XDestroyWindow(display.get(), window);
            }
            return conf::exp::unexpected(conf::fmt::format("Failed to create window: {}", errorHandler.describeOrDefault("XCreateWindow failed")));
        }
    }

    WindowPtr windowPtr(window, detail::XDestroyWindowDispatch(display.get()));
    configureCreatedWindow(display.get(), window, config, rect);

    return std::tuple{std::move(display), std::move(colormapPtr), std::move(windowPtr)};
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

conf::exp::expected<OutputInfoPtr, std::string> makeOutputInfo(Display* display, ScreenResources* resources, RROutput output)
{
    if (!display)
    {
        return conf::exp::unexpected("Display pointer is null!"s);
    }
    if (!resources)
    {
        return conf::exp::unexpected("Screen resources pointer is null!"s);
    }

    ::XRROutputInfo* outputInfo = XRRGetOutputInfo(display, resources, output);
    if (!outputInfo)
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to get output info for output {}!", output));
    }

    return OutputInfoPtr(outputInfo, detail::XFreeOutputInfoDispatch());
}

conf::exp::expected<CrtcInfoPtr, std::string> makeCrtcInfo(Display* display, ScreenResources* resources, RRCrtc crtc)
{
    if (!display)
    {
        return conf::exp::unexpected("Display pointer is null!"s);
    }
    if (!resources)
    {
        return conf::exp::unexpected("Screen resources pointer is null!"s);
    }

    ::XRRCrtcInfo* crtcInfo = XRRGetCrtcInfo(display, resources, crtc);
    if (!crtcInfo)
    {
        return conf::exp::unexpected(conf::fmt::format("Failed to get CRTC info for CRTC {}!", crtc));
    }

    return CrtcInfoPtr(crtcInfo, detail::XFreeCrtcInfoDispatch());
}
// LCOV_EXCL_STOP

} // namespace morpheus::gfx::x11
