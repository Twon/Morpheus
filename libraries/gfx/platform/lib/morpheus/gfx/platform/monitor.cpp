#include <morpheus/core/conformance/ranges_to.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/os.hpp>

namespace morpheus::gfx
{

auto enumerateMonitors() -> std::vector<Monitor>
{
    return os::enumerateMonitors() | conf::ranges_to::to<std::vector<Monitor>>();
}

} // namespace morpheus::gfx
