#pragma once
#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/gl4/platform.hpp>
#include <morpheus/gfx/platform/adapter.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>

#include <string>
#include <vector>

namespace morpheus::gfx::gl4
{

/// \class Traits
///     Traits class describing the traits of a GL render system.
/// \tparam W
///     The type of rendering window.
template <concepts::RenderWindow W>
struct Traits
{
    using RenderWindow = W;
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS) || (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
    using Adapter = platform::Adapter;

    [[nodiscard]] static auto enumerateAdapters() { return platform::enumerateAdapters(); }
#else
    using Adapter = gfx::Adapter<std::string>;

    [[nodiscard]] static auto enumerateAdapters() -> std::vector<Adapter> { return {}; }
#endif
};

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)

using GL4Traits = Traits<platform::RenderWindow>;

#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)

struct GL4Traits
{
    using RenderWindow = int;
    using Adapter = platform::Adapter;

    [[nodiscard]] static auto enumerateAdapters() { return platform::enumerateAdapters(); }
};

#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)

struct GL4Traits
{
    using RenderWindow = int;
    using Adapter = gfx::Adapter<std::string>;

    [[nodiscard]] static auto enumerateAdapters() -> std::vector<Adapter> { return {}; }
};

#endif

} // namespace morpheus::gfx::gl4
