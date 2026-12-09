#include <morpheus/core/base/exceptions.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/gfx/platform/x11/render_window.hpp>

#include <boost/scope/scope_exit.hpp>

#include <X11/Xlib.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace morpheus::gfx::x11
{

namespace
{

constexpr std::size_t kErrorTextBufferSize = 256u;

[[nodiscard]] constexpr auto isSerialAtOrAfter(unsigned long const eventSerial, unsigned long const startSerial) noexcept -> bool
{
    return static_cast<long>(eventSerial - startSerial) >= 0;
}

struct XFreeDeleter
{
    void operator()(char* const ptr) const noexcept
    {
        if (ptr != nullptr)
        {
            XFree(ptr);
        }
    }
};

// LCOV_EXCL_START
class ScopedXErrorHandler
{
public:
    explicit ScopedXErrorHandler(::Display* const display) noexcept
        : mLock(sMutex)
        , mDisplay(display)
        , mRestore(RestoreHandler{display, installHandler(display)})
    {}

    auto syncAndCheck() noexcept -> bool
    {
        if (mDisplay != nullptr)
        {
            XSync(mDisplay, False);
        }
        return (sCapturedError.load(std::memory_order_acquire) & kErrorOccurredBit) != 0u;
    }

    [[nodiscard]] auto describeOrDefault(std::string_view const fallback) const -> std::string
    {
        auto const captured = sCapturedError.load(std::memory_order_acquire);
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

private:
    static constexpr std::uint32_t kErrorOccurredBit = 1u << 31u;
    static constexpr std::uint32_t kErrorCodeShift = 16u;
    static constexpr std::uint32_t kRequestCodeShift = 8u;
    static constexpr std::uint32_t kByteMask = 0xFFu;

    struct RestoreHandler
    {
        ::Display* display = nullptr;
        XErrorHandler previous = nullptr;

        void operator()() const noexcept
        {
            if (display != nullptr)
            {
                XSync(display, False);
            }
            XSetErrorHandler(previous);
            sTargetDisplay.store(nullptr, std::memory_order_release);
            sPreviousHandler.store(nullptr, std::memory_order_release);
        }
    };

    static auto installHandler(::Display* const display) noexcept -> XErrorHandler
    {
        sCapturedError.store(0u, std::memory_order_release);
        sStartSerial.store(display != nullptr ? NextRequest(display) : 0ul, std::memory_order_release);
        sTargetDisplay.store(display, std::memory_order_release);
        auto const previous = XSetErrorHandler(&ScopedXErrorHandler::handleError);
        sPreviousHandler.store(previous, std::memory_order_release);
        return previous;
    }

    static auto handleError(::Display* const display, ::XErrorEvent* const event) noexcept -> int
    {
        ::Display const* const targetDisplay = sTargetDisplay.load(std::memory_order_acquire);
        auto const startSerial = sStartSerial.load(std::memory_order_acquire);

        bool const matchesDisplay = targetDisplay != nullptr && display == targetDisplay;
        bool const matchesSerial = event != nullptr && isSerialAtOrAfter(event->serial, startSerial);
        if (matchesDisplay && matchesSerial)
        {
            std::uint32_t const packed = kErrorOccurredBit | (static_cast<std::uint32_t>(event->error_code) << kErrorCodeShift) |
                                         (static_cast<std::uint32_t>(event->request_code) << kRequestCodeShift) | static_cast<std::uint32_t>(event->minor_code);
            std::uint32_t expected = 0u;
            sCapturedError.compare_exchange_strong(expected, packed, std::memory_order_acq_rel);
            return 0;
        }

        if (auto const previous = sPreviousHandler.load(std::memory_order_acquire); previous != nullptr)
        {
            return previous(display, event);
        }
        return 0;
    }

    inline static std::mutex sMutex{};
    inline static std::atomic<::Display*> sTargetDisplay{nullptr};
    inline static std::atomic<unsigned long> sStartSerial{0ul};
    inline static std::atomic<XErrorHandler> sPreviousHandler{nullptr};
    inline static std::atomic<std::uint32_t> sCapturedError{0u};

    std::scoped_lock<std::mutex> mLock;
    ::Display* mDisplay = nullptr;
    boost::scope::scope_exit<RestoreHandler> mRestore;
};
// LCOV_EXCL_STOP

} // namespace

// LCOV_EXCL_START
RenderWindow::RenderWindow(Config const& config, DisplayPtr&& display, WindowPtr&& window)
    : gfx::RenderWindow(config)
    , mDisplay(display.get())
    , mWindowHandle(window.get())
    , mOwnedDisplay(std::move(display))
    , mOwnedWindow(std::move(window))
{
    // Set the window name
    XStoreName(mDisplay, mWindowHandle, config.windowName.c_str());
}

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
    , mOwnedWindow(std::move(rhs.mOwnedWindow))
{}

RenderWindow& RenderWindow::operator=(RenderWindow&& rhs) noexcept
{
    if (this != &rhs)
    {
        bool const rhsBorrowsOurWindow =
            mOwnedWindow.allocated() && !rhs.mOwnedWindow.allocated() && rhs.mDisplay == mDisplay && rhs.mWindowHandle == mOwnedWindow.get();
        bool const rhsBorrowsOurDisplay = static_cast<bool>(mOwnedDisplay) && !static_cast<bool>(rhs.mOwnedDisplay) && rhs.mDisplay == mOwnedDisplay.get();

        // Destroy the existing owned X11 window while its display connection is still open,
        // preserving ownership if rhs is a non-owning wrapper referencing the same handles.
        if (!rhsBorrowsOurWindow)
        {
            mOwnedWindow.reset();
        }
        if (!rhsBorrowsOurDisplay)
        {
            mOwnedDisplay.reset();
            mOwnedDisplay = std::move(rhs.mOwnedDisplay);
        }
        if (!rhsBorrowsOurWindow)
        {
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
                return conf::exp::unexpected("Requested monitor '" + config.monitor->name() + "' was not found!");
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

auto RenderWindow::create(Display* const display, WindowHandle const window, Config const& config) -> Expected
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

    Config resolvedConfig = config;
    auto const maxCoord = static_cast<int>(std::numeric_limits<std::uint16_t>::max());
    resolvedConfig.startX = static_cast<std::uint16_t>(std::clamp(attrs.x, 0, maxCoord));
    resolvedConfig.startY = static_cast<std::uint16_t>(std::clamp(attrs.y, 0, maxCoord));
    if (attrs.width > 0 && attrs.height > 0)
    {
        resolvedConfig.width = static_cast<std::uint16_t>(std::clamp(attrs.width, 0, maxCoord));
        resolvedConfig.height = static_cast<std::uint16_t>(std::clamp(attrs.height, 0, maxCoord));
    }

    char* rawTitle = nullptr;
    if (XFetchName(display, window, &rawTitle) != 0)
    {
        std::unique_ptr<char, XFreeDeleter> const fetchedTitle(rawTitle);
        if (fetchedTitle && fetchedTitle.get()[0] != '\0')
        {
            resolvedConfig.windowName = fetchedTitle.get();
        }
    }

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
    mStartX = static_cast<std::uint16_t>(std::clamp(attrs.x, 0, maxCoord));
    mStartY = static_cast<std::uint16_t>(std::clamp(attrs.y, 0, maxCoord));
    mWidth = static_cast<std::uint16_t>(std::clamp(attrs.width, 0, maxCoord));
    mHeight = static_cast<std::uint16_t>(std::clamp(attrs.height, 0, maxCoord));
}

void RenderWindow::run()
{
    if (!hasValidNativeWindow())
    {
        return;
    }

    Atom const wmDeleteWindow = XInternAtom(mDisplay, "WM_DELETE_WINDOW", False);
    XEvent event{};
    while (XNextEvent(mDisplay, &event) == 0)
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
