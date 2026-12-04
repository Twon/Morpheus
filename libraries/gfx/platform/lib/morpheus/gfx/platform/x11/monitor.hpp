#pragma once

#include <morpheus/core/concurrency/generator.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/video_mode.hpp>

#include <vector>

namespace morpheus::gfx::x11
{

concurrency::Generator<Monitor> enumerateMonitors() noexcept;

/// Enumerate all unique display video modes supported by the specified X11 display.
[[nodiscard]] auto enumerateVideoModes(Monitor const& monitor) -> std::vector<VideoMode>;

} // namespace morpheus::gfx::x11
