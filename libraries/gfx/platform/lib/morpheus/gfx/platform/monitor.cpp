#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/os.hpp>

namespace morpheus::gfx
{

auto enumerateMonitors() -> std::vector<Monitor>
{
#if defined(__cpp_lib_ranges_to_container) && (__cpp_lib_ranges_to_container >= 202202L)
    return os::enumerateMonitors() | conf::ranges::to<std::vector<Monitor>>();
#else
    std::vector<Monitor> monitors;
    for (auto const& monitor : os::enumerateMonitors())
    {
        // LCOV_EXCL_START
        monitors.push_back(monitor);
        // LCOV_EXCL_STOP
    }
    return monitors;
#endif
}

} // namespace morpheus::gfx
