
#include "morpheus/core/base/prerequisites.hpp"
#include "morpheus/core/conformance/format.hpp"
#include "morpheus/core/conformance/ranges.hpp"
#include "morpheus/gfx/platform/monitor.hpp"
#include "morpheus/gfx/platform/render_target.hpp"
#include "morpheus/gfx/platform/render_window.hpp"

#include <boost/program_options/options_description.hpp>
#include <boost/program_options/value_semantic.hpp>
#include <fn/optional.hpp>

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

namespace morpheus::gfx
{

auto formatMonitorOptionDescription(std::span<Monitor const> const monitors) -> std::string
{
    if (monitors.empty())
    {
        return "The name of the monitor on which to create the Window (no active monitors detected).";
    }

    std::string description = "The name of the monitor on which to create the Window.\nAvailable monitors:";
    for (auto const& mon : monitors)
    {
        description += conf::fmt::format("\n  - {:h}", mon);
    }
    return description;
}

//---------------------------------------------------------------------------------------------------------------------

void WindowConfig::addOptions(boost::program_options::options_description& options)
{
    auto const availableMonitors = enumerateMonitors();
    addOptions(options, availableMonitors);
}

//---------------------------------------------------------------------------------------------------------------------

void WindowConfig::addOptions(boost::program_options::options_description& options, std::span<Monitor const> const availableMonitors)
{
    namespace po = boost::program_options;
    std::string const monitorDescription = formatMonitorOptionDescription(availableMonitors);
    std::vector<Monitor> monitorsCopy(availableMonitors.begin(), availableMonitors.end());

    // clang-format off
    options.add_options()
        ("window-name", po::value(&windowName)->default_value(windowName), "The title of the Window.")
        ("width", po::value(&width)->default_value(width), "Width in pixels of the window.")
        ("height", po::value(&height)->default_value(height), "Height in pixels of the window.")
        ("colour-depth", po::value(&colourDepth)->default_value(colourDepth), "Colour depth in bits per pixel.")
        ("start-x", po::value(&startX)->default_value(startX), "Starting pixel in the x-dimension for the Window.")
        ("start-y", po::value(&startY)->default_value(startY), "Starting pixel in the y-dimension for the Window.")
        ("full-screen", po::value(&fullScreen)->default_value(fullScreen), "Is the window to be started in full screen mode")
        ("visible", po::value(&visible)->default_value(visible), "Is the window initially visible")
        ("monitor",
         po::value<std::string>()->notifier(
             [this, monitors = std::move(monitorsCopy)](std::string const& monitorName)
             {
                 if (!monitorName.empty())
                 {
                     Monitor const requested{monitorName, 0, 0, 0, 0, false};
                     monitor = resolveMonitor(requested, monitors).value_or(requested);
                 }
             }),
         monitorDescription.c_str());
    // clang-format on
}

//---------------------------------------------------------------------------------------------------------------------

auto resolveMonitor(fn::optional<Monitor> const& requested, std::span<Monitor const> const monitors) -> fn::optional<Monitor>
{
    if (requested.has_value())
    {
        auto const it = conf::ranges::find_if(monitors, [&](Monitor const& candidate) { return candidate.name() == requested->name(); });
        if (it != monitors.end())
        {
            return *it;
        }
        if (requested->width() > 0 && requested->height() > 0)
        {
            return requested;
        }
        return std::nullopt;
    }

    if (monitors.empty())
    {
        return std::nullopt;
    }

    auto const primaryIt = conf::ranges::find_if(monitors, [](Monitor const& candidate) { return candidate.primary(); });
    if (primaryIt != monitors.end())
    {
        return *primaryIt;
    }
    return monitors.front();
}

//---------------------------------------------------------------------------------------------------------------------

auto calculateWindowRect(WindowConfig const& config, fn::optional<Monitor> const& monitor) noexcept -> WindowRect
{
    if (!monitor.has_value() || monitor->width() == 0 || monitor->height() == 0)
    {
        if (config.fullScreen)
        {
            return WindowRect{0, 0, config.width, config.height};
        }
        return WindowRect{static_cast<Monitor::PixelDiff>(config.startX), static_cast<Monitor::PixelDiff>(config.startY), config.width, config.height};
    }

    auto const maxDim = static_cast<Monitor::Pixels>(std::numeric_limits<std::uint16_t>::max());
    auto const monWidth = static_cast<std::uint16_t>(std::min(monitor->width(), maxDim));
    auto const monHeight = static_cast<std::uint16_t>(std::min(monitor->height(), maxDim));

    auto const clampedWidth = std::min(config.width, monWidth);
    auto const clampedHeight = std::min(config.height, monHeight);

    if (config.fullScreen)
    {
        return WindowRect{monitor->startX(), monitor->startY(), clampedWidth, clampedHeight};
    }

    auto const maxRelX = static_cast<std::uint16_t>(monWidth - clampedWidth);
    auto const maxRelY = static_cast<std::uint16_t>(monHeight - clampedHeight);
    auto const relX = std::min(config.startX, maxRelX);
    auto const relY = std::min(config.startY, maxRelY);

    return WindowRect{
        monitor->startX() + static_cast<Monitor::PixelDiff>(relX), monitor->startY() + static_cast<Monitor::PixelDiff>(relY), clampedWidth, clampedHeight};
}

//---------------------------------------------------------------------------------------------------------------------

RenderWindow::RenderWindow(Config const& config)
    : RenderTarget(config.width, config.height, config.colourDepth)
    , mStartX(config.startX)
    , mStartY(config.startY)
    , mWindowName(config.windowName)
    , mFullScreen(config.fullScreen)
    , mMonitor(config.monitor)
{}

RenderWindow::RenderWindow(RenderWindow&& rhs) noexcept
    : RenderTarget(std::move(rhs))
    , mStartX(std::exchange(rhs.mStartX, std::uint16_t{0u}))
    , mStartY(std::exchange(rhs.mStartY, std::uint16_t{0u}))
    , mRefreshRate(std::exchange(rhs.mRefreshRate, std::uint16_t{0u}))
    , mWindowName(std::move(rhs.mWindowName))
    , mFullScreen(std::exchange(rhs.mFullScreen, false))
    , mMonitor(std::exchange(rhs.mMonitor, std::nullopt))
{}

auto RenderWindow::operator=(RenderWindow&& rhs) noexcept -> RenderWindow&
{
    if (this != &rhs)
    {
        RenderTarget::operator=(std::move(rhs));
        mStartX = std::exchange(rhs.mStartX, std::uint16_t{0u});
        mStartY = std::exchange(rhs.mStartY, std::uint16_t{0u});
        mRefreshRate = std::exchange(rhs.mRefreshRate, std::uint16_t{0u});
        mWindowName = std::move(rhs.mWindowName);
        mFullScreen = std::exchange(rhs.mFullScreen, false);
        mMonitor = std::exchange(rhs.mMonitor, std::nullopt);
    }
    return *this;
}

//---------------------------------------------------------------------------------------------------------------------

} // namespace morpheus::gfx
