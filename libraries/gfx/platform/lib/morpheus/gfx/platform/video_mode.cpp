#include <morpheus/gfx/platform/os.hpp>
#include <morpheus/gfx/platform/video_mode.hpp>

namespace morpheus::gfx
{

auto enumerateVideoModes(Monitor const& monitor) -> std::vector<VideoMode>
{
    return os::enumerateVideoModes(monitor);
}

} // namespace morpheus::gfx
