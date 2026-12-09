#pragma once

#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/gl4/native.hpp>
#include <morpheus/gfx/platform/adapter.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>

#include <string>
#include <vector>

namespace morpheus::gfx::gl4
{

/// \class AdapterTraits
///     Traits describing native OpenGL adapter discovery for the current OS.
struct AdapterTraits
{
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS) || (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
    using Adapter = native::Adapter;

    [[nodiscard]] static auto enumerateAdapters() { return native::enumerateAdapters(); }
#else
    using Adapter = gfx::Adapter<std::string>;

    [[nodiscard]] static auto enumerateAdapters() -> std::vector<Adapter> { return {}; }
#endif
};

/// \class Traits
///     Traits class describing the traits of a GL render system.
/// \tparam W
///     The type of rendering window.
template <concepts::RenderWindow W>
struct Traits : AdapterTraits
{
    using RenderWindow = W;
};

using GL4Traits = Traits<native::RenderWindow>;

} // namespace morpheus::gfx::gl4
