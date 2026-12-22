
#include <morpheus/core/base/prerequisites.hpp>
#include <morpheus/core/conformance/ranges.hpp>
#include <morpheus/gfx/platform/x11/monitor.hpp>
#include <morpheus/gfx/platform/x11/primitives.hpp>

#include <X11/Xlib.h>
#include <X11/extensions/Xrandr.h>

#include <cmath>
#include <string>
#include <vector>

using namespace std::literals;

namespace morpheus::gfx::x11
{

auto enumerateMonitors() noexcept -> concurrency::Generator<Monitor>
{
    // LCOV_EXCL_START
    auto gfxPimitives = makeDisplay()
                            .and_then(
                                [](DisplayPtr&& display) -> fn::expected<std::tuple<DisplayPtr, Window>, std::string>
                                {
                                    auto window = DefaultRootWindow(display.get());
                                    return std::tuple{std::move(display), std::move(window)};
                                })
                            .and_then(
                                [](std::tuple<DisplayPtr, Window>&& resources) -> fn::expected<std::tuple<DisplayPtr, Window, ScreenResourcePtr>, std::string>
                                {
                                    auto&& [display, root] = std::move(resources);
                                    auto screenRes = makeScreenResource(display.get(), root);
                                    if (!screenRes.has_value())
                                    {
                                        return fn::unexpected("Failed to create screen resource!"s);
                                    }
                                    return std::tuple(std::move(display), std::move(root), std::move(screenRes).value());
                                });

    if (!gfxPimitives.has_value())
    {
        co_return;
    }

    auto& [display, root, resources] = gfxPimitives.value();
    RROutput primary = XRRGetOutputPrimary(display.get(), root);

    for (int i = 0; i < resources->noutput; ++i)
    {
        auto outputRes = makeOutputInfo(display.get(), resources.get(), resources->outputs[i]);
        if (!outputRes.has_value())
        {
            continue;
        }

        auto const& output = outputRes.value();
        if (output->connection == RR_Connected)
        {
            auto crtcRes = makeCrtcInfo(display.get(), resources.get(), output->crtc);
            if (crtcRes.has_value())
            {
                auto const& crtc = crtcRes.value();
                co_yield Monitor{output->name,
                                 static_cast<Monitor::PixelDiff>(crtc->x),
                                 static_cast<Monitor::PixelDiff>(crtc->y),
                                 static_cast<Monitor::Pixels>(crtc->width),
                                 static_cast<Monitor::Pixels>(crtc->height),
                                 // X11 allows for there to be no primary monitor set, in which case we just the monitor as coordinates (0, 0) as primary.
                                 (primary == 0) ? crtc->x == 0 && crtc->y == 0 : (resources->outputs[i] == primary)};
            }
        }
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
    auto displayRes = makeDisplay();
    if (!displayRes.has_value())
    {
        return modes;
    }

    auto& display = displayRes.value();
    auto const root = DefaultRootWindow(display.get());
    auto screenRes = makeScreenResource(display.get(), root);
    if (!screenRes.has_value())
    {
        return modes;
    }

    auto const& resources = screenRes.value();
    for (int i = 0; i < resources->noutput; ++i)
    {
        auto outputRes = makeOutputInfo(display.get(), resources.get(), resources->outputs[i]);
        if (!outputRes.has_value())
        {
            continue;
        }

        auto const& output = outputRes.value();
        bool const matched = (output->connection == RR_Connected) && (output->name != nullptr) && (monitor.name() == output->name);
        if (matched)
        {
            for (int m = 0; m < output->nmode; ++m)
            {
                RRMode const modeId = output->modes[m];
                for (int r = 0; r < resources->nmode; ++r)
                {
                    auto const& modeInfo = resources->modes[r];
                    if (modeInfo.id != modeId)
                    {
                        continue;
                    }

                    std::uint16_t refreshRate = 60u;
                    if (modeInfo.hTotal > 0 && modeInfo.vTotal > 0 && modeInfo.dotClock > 0)
                    {
                        double const rate =
                            static_cast<double>(modeInfo.dotClock) / (static_cast<double>(modeInfo.hTotal) * static_cast<double>(modeInfo.vTotal));
                        if (rate > 0.0)
                        {
                            refreshRate = static_cast<std::uint16_t>(std::lround(rate));
                        }
                    }

                    VideoMode const vm{static_cast<std::uint16_t>(modeInfo.width), static_cast<std::uint16_t>(modeInfo.height), 32, refreshRate};
                    if (conf::ranges::find(modes, vm) == modes.end())
                    {
                        modes.push_back(vm);
                    }
                    break;
                }
            }
            break;
        }
    }

    conf::ranges::sort(modes);
    return modes;
    // LCOV_EXCL_STOP
}

} // namespace morpheus::gfx::x11
