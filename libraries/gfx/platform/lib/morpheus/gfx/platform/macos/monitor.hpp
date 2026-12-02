#pragma once

#include <morpheus/core/concurrency/generator.hpp>
#include <morpheus/gfx/platform/monitor.hpp>
#include <morpheus/gfx/platform/video_mode.hpp>

#include <vector>

namespace morpheus::gfx::macos
{

[[nodiscard]] auto enumerateMonitors() -> concurrency::Generator<Monitor>;

[[nodiscard]] auto enumerateVideoModes() -> std::vector<VideoMode>;

} // namespace morpheus::gfx::macos
