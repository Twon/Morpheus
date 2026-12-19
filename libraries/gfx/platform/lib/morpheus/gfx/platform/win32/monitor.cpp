
#include <morpheus/core/base/prerequisites.hpp>
#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/win32/monitor.hpp>

#include <vector>

namespace morpheus::gfx::win32
{

BOOL CALLBACK MonitorEnumProc(HMONITOR hMon, HDC, LPRECT, LPARAM lParam)
{
    // LCOV_EXCL_START
    std::vector<Monitor>* monitors = reinterpret_cast<std::vector<Monitor>*>(lParam);
    MONITORINFOEX info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfo(hMon, &info))
    {
        monitors->emplace_back(Monitor{info.szDevice,
                                       static_cast<Monitor::PixelDiff>(info.rcMonitor.left),
                                       static_cast<Monitor::PixelDiff>(info.rcMonitor.top),
                                       static_cast<Monitor::Pixels>(info.rcMonitor.right - info.rcMonitor.left),
                                       static_cast<Monitor::Pixels>(info.rcMonitor.bottom - info.rcMonitor.top),
                                       (info.dwFlags & MONITORINFOF_PRIMARY) != 0});
    }
    return TRUE;
    // LCOV_EXCL_STOP
}

auto enumerateMonitors() noexcept -> concurrency::Generator<Monitor>
{
    // LCOV_EXCL_START
    std::vector<Monitor> result;
    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&result));
    for (auto const& monitor : result)
    {
        co_yield monitor;
    }
    // LCOV_EXCL_STOP
}

auto enumerateVideoModes(Monitor const& monitor) -> std::vector<VideoMode>
{
    std::vector<VideoMode> modes;
    if (monitor.name().empty())
    {
        return modes;
    }
    // LCOV_EXCL_START
    DEVMODE devMode{};
    devMode.dmSize = sizeof(DEVMODE);
    for (DWORD modeNum = 0; EnumDisplaySettings(monitor.name().c_str(), modeNum, &devMode); ++modeNum)
    {
        if (devMode.dmBitsPerPel != 16 && devMode.dmBitsPerPel != 24 && devMode.dmBitsPerPel != 32)
        {
            continue;
        }
        auto const refreshRate = devMode.dmDisplayFrequency > 0 ? static_cast<std::uint16_t>(devMode.dmDisplayFrequency) : static_cast<std::uint16_t>(60u);
        VideoMode const vm{static_cast<std::uint16_t>(devMode.dmPelsWidth),
                           static_cast<std::uint16_t>(devMode.dmPelsHeight),
                           static_cast<std::uint16_t>(devMode.dmBitsPerPel),
                           refreshRate};
        if (conf::ranges::find(modes, vm) == modes.end())
        {
            modes.push_back(vm);
        }
    }
    // LCOV_EXCL_STOP

    conf::ranges::sort(modes);
    return modes;
}

} // namespace morpheus::gfx::win32
