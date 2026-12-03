#include <morpheus/gfx/platform/os.hpp>
#include <morpheus/gfx/platform/video_mode.hpp>

namespace morpheus::gfx
{

auto enumerateVideoModes() -> std::vector<VideoMode>
{
    return os::enumerateVideoModes();
}

} // namespace morpheus::gfx
