#pragma once

#include <morpheus/core/conformance/expected.hpp>
// #include <morpheus/gfx/gl4/prerequisites.hpp>
#include <morpheus/gfx/platform/render_system.hpp>

#include <string>
#include <string_view>

namespace morpheus::gfx::gl4
{

/// \class RenderSystem
///     Rendering system abstraction based upon the OpenGL 4 graphics API.
/// \tparam T
///     The traits of the rendering system.
template <class T>
class RenderSystem : public gfx::RenderSystem
{
public:
    using RenderWindow = typename T::RenderWindow;
    using Window = RenderWindow;
    using Adapter = typename T::Adapter;

    RenderSystem(RenderSystem const&) = delete;
    RenderSystem& operator=(RenderSystem const&) = delete;

    RenderSystem(RenderSystem&&) = default;
    RenderSystem& operator=(RenderSystem&&) = default;

    /// Get the name of the underlying graphic API.
    [[nodiscard]] static constexpr auto getGraphicsApi() noexcept -> std::string_view { return "Open GL 4"; }

    /// Get the description of the underlying graphic API.
    [[nodiscard]] static constexpr auto getGraphicsApiDescription() noexcept -> std::string_view;

    /// Enumerate available OpenGL 4 adapters before constructing a RenderSystem.
    [[nodiscard]] static auto enumerateAdapters() { return T::enumerateAdapters(); }

    [[nodiscard]] static auto create() -> conf::exp::expected<RenderSystem, std::string>;

    /// Creates an OpenGL 4 render window backed by the platform OS window and OpenGL context.
    template <typename W = RenderWindow>
    requires requires(typename W::Config const& cfg) { W::create(cfg); }
    [[nodiscard]] auto createWindow(typename W::Config const& config = {}) const
    {
        return W::create(config);
    }

    /// Creates an OpenGL 4 render window attached to an externally owned native OS window handle.
    /// \note The caller retains ownership of the external OS window handle.
    template <typename W = RenderWindow>
    requires requires(typename W::WindowHandle handle, typename W::Config const& cfg) { W::create(handle, cfg); }
    [[nodiscard]] auto createWindow(typename W::WindowHandle handle, typename W::Config const& config = {}) const
    {
        return W::create(handle, config);
    }

private:
    RenderSystem() = default;
};

template <class T>
auto RenderSystem<T>::create() -> conf::exp::expected<RenderSystem<T>, std::string>
{
    return RenderSystem<T>{};
}

template <class T>
constexpr auto RenderSystem<T>::getGraphicsApiDescription() noexcept -> std::string_view
{
    return "OpenGL 4.x Core: Proven cross-platform graphics standard with wide hardware support.";
}

} // namespace morpheus::gfx::gl4
