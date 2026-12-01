#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/macos/detail/monitor.hpp>
#include <morpheus/gfx/platform/macos/monitor.hpp>

#include <CoreGraphics/CoreGraphics.h>

#include <algorithm>
#include <vector>

namespace morpheus::gfx::macos
{

auto enumerateMonitors() -> concurrency::Generator<Monitor>
{
    // LCOV_EXCL_START
    static constexpr detail::SystemCoreGraphicsApi api{};
    return detail::enumerateMonitors(api);
    // LCOV_EXCL_STOP
}

auto enumerateVideoModes() -> std::vector<VideoMode>
{
    // LCOV_EXCL_START
    @autoreleasepool
    {
        static constexpr detail::SystemCoreGraphicsApi api{};
        return detail::enumerateVideoModes(api);
    }
    // LCOV_EXCL_STOP
}

} // namespace morpheus::gfx::macos
