#include <morpheus/gfx/platform/macos/detail/monitor.hpp>
#include <morpheus/gfx/platform/macos/monitor.hpp>

#include <CoreGraphics/CoreGraphics.h>
#include <CoreVideo/CoreVideo.h>

#include <type_traits>
#include <vector>

namespace morpheus::gfx::macos
{

namespace detail
{

static_assert(std::is_same_v<DisplayId, ::CGDirectDisplayID>);
static_assert(kDisplayErrorSuccess == kCGErrorSuccess);

// LCOV_EXCL_START
auto SystemCoreGraphicsApi::getActiveDisplayList(std::uint32_t const maxDisplays, DisplayId* const activeDisplays, std::uint32_t* const displayCount) noexcept
    -> DisplayError
{
    return static_cast<DisplayError>(::CGGetActiveDisplayList(maxDisplays, activeDisplays, displayCount));
}

auto SystemCoreGraphicsApi::displayBounds(DisplayId const displayId) noexcept -> DisplayRect
{
    CGRect const bounds = ::CGDisplayBounds(displayId);
    return DisplayRect{
        static_cast<double>(bounds.origin.x),
        static_cast<double>(bounds.origin.y),
        static_cast<double>(bounds.size.width),
        static_cast<double>(bounds.size.height),
    };
}

auto SystemCoreGraphicsApi::displayIsMain(DisplayId const displayId) noexcept -> bool
{
    return ::CGDisplayIsMain(displayId) != 0;
}

auto SystemCoreGraphicsApi::copyAllDisplayModes(DisplayId const displayId) noexcept -> DisplayModeListHandle
{
    return ::CGDisplayCopyAllDisplayModes(displayId, nullptr);
}

auto SystemCoreGraphicsApi::modeListCount(DisplayModeListHandle const modeList) noexcept -> std::size_t
{
    return modeList != nullptr ? static_cast<std::size_t>(::CFArrayGetCount(static_cast<CFArrayRef>(modeList))) : 0u;
}

auto SystemCoreGraphicsApi::modeListAt(DisplayModeListHandle const modeList, std::size_t const index) noexcept -> DisplayModeHandle
{
    return ::CFArrayGetValueAtIndex(static_cast<CFArrayRef>(modeList), static_cast<CFIndex>(index));
}

void SystemCoreGraphicsApi::releaseModeList(DisplayModeListHandle const modeList) noexcept
{
    if (modeList != nullptr)
    {
        ::CFRelease(static_cast<CFArrayRef>(modeList));
    }
}

auto SystemCoreGraphicsApi::modeGetWidth(DisplayModeHandle const mode) noexcept -> std::size_t
{
    return ::CGDisplayModeGetWidth(static_cast<CGDisplayModeRef>(const_cast<void*>(mode)));
}

auto SystemCoreGraphicsApi::modeGetHeight(DisplayModeHandle const mode) noexcept -> std::size_t
{
    return ::CGDisplayModeGetHeight(static_cast<CGDisplayModeRef>(const_cast<void*>(mode)));
}

auto SystemCoreGraphicsApi::modeGetRefreshRate(DisplayModeHandle const mode) noexcept -> double
{
    return ::CGDisplayModeGetRefreshRate(static_cast<CGDisplayModeRef>(const_cast<void*>(mode)));
}

auto SystemCoreGraphicsApi::displayRefreshRate(DisplayId const displayId) noexcept -> double
{
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    CVDisplayLinkRef displayLink = nullptr;
    if (::CVDisplayLinkCreateWithCGDisplay(displayId, &displayLink) != kCVReturnSuccess || displayLink == nullptr)
    {
        return 0.0;
    }

    CVTime const time = ::CVDisplayLinkGetNominalOutputVideoRefreshPeriod(displayLink);
    ::CVDisplayLinkRelease(displayLink);
#pragma clang diagnostic pop

    if ((time.flags & kCVTimeIsIndefinite) == 0 && time.timeScale > 0 && time.timeValue > 0)
    {
        return static_cast<double>(time.timeScale) / static_cast<double>(time.timeValue);
    }

    return 0.0;
}
// LCOV_EXCL_STOP

} // namespace detail

auto enumerateMonitors() -> concurrency::Generator<Monitor>
{
    // LCOV_EXCL_START
    static constexpr detail::SystemCoreGraphicsApi api{};
    return detail::enumerateMonitors(api);
    // LCOV_EXCL_STOP
}

auto enumerateVideoModes(Monitor const& monitor) -> std::vector<VideoMode>
{
    // LCOV_EXCL_START
    @autoreleasepool
    {
        static constexpr detail::SystemCoreGraphicsApi api{};
        return detail::enumerateVideoModes(monitor, api);
    }
    // LCOV_EXCL_STOP
}

} // namespace morpheus::gfx::macos
