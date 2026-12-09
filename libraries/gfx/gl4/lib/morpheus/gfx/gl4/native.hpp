#pragma once

#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/gl4/prerequisites.hpp>

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)

// clang-format off
#include <morpheus/gfx/gl4/wgl/adapter.hpp>
#include <morpheus/gfx/gl4/wgl/context.hpp>
#include <morpheus/gfx/gl4/wgl/render_window.hpp>
#include <morpheus/gfx/gl4/wgl/video_mode.hpp>
// clang-format on

namespace morpheus::gfx::gl4
{

namespace native = wgl;

} // namespace morpheus::gfx::gl4

#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)

// clang-format off
#include <morpheus/gfx/gl4/agl/adapter.hpp>
#include <morpheus/gfx/gl4/agl/context.hpp>
#include <morpheus/gfx/gl4/agl/render_window.hpp>
// clang-format on

namespace morpheus::gfx::gl4
{

namespace native = agl;

} // namespace morpheus::gfx::gl4

#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)

// clang-format off
#include <morpheus/gfx/gl4/xgl/context.hpp>
#include <morpheus/gfx/gl4/xgl/render_window.hpp>
// clang-format on

namespace morpheus::gfx::gl4
{

namespace native = xgl;

} // namespace morpheus::gfx::gl4

#endif
