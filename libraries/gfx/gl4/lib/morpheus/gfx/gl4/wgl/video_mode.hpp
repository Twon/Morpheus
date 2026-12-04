#pragma once

#include <morpheus/gfx/platform/video_mode.hpp>
#include <morpheus/gfx/platform/win32/monitor.hpp>

namespace morpheus::gfx::gl4::wgl
{

using VideoMode = gfx::VideoMode;
using win32::enumerateVideoModes;

} // namespace morpheus::gfx::gl4::wgl
