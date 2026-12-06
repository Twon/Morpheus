#include <morpheus/gfx/metal/render_system.hpp>

namespace morpheus::gfx::metal
{

auto RenderSystem::createWindow(Window::Config const& config) const -> Window::Expected
{
    return Window::create(config);
}

} // namespace morpheus::gfx::metal
