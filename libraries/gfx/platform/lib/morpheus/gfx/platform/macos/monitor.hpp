#pragma once

#include <morpheus/core/concurrency/generator.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/video_mode.hpp>

#include <vector>

namespace morpheus::gfx::macos
{

/// Enumerate all active macOS displays.
[[nodiscard]] auto enumerateMonitors() -> concurrency::Generator<Monitor>;

/// Enumerate all unique display video modes supported by active macOS displays.
[[nodiscard]] auto enumerateVideoModes() -> std::vector<VideoMode>;

} // namespace morpheus::gfx::macos
