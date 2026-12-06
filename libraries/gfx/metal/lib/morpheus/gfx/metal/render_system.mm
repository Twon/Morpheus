#include <morpheus/gfx/metal/render_system.hpp>

namespace morpheus::gfx::metal
{

auto RenderSystem::create() -> conf::exp::expected<RenderSystem, std::string>
{
    return RenderSystem{};
}

auto RenderSystem::createWindow(Window::Config const& config) const -> Window::Expected
{
    return Window::create(config);
}

auto RenderSystem::createWindow(Window::WindowHandle const handle, Window::Config const& config) const -> Window::Expected
{
    return Window::create(handle, config);
}

} // namespace morpheus::gfx::metal
