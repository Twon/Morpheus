#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/metal/adapter.hpp>
#include <morpheus/gfx/platform/macos/render_window.hpp>

#include <string>
#include <string_view>

namespace morpheus::gfx::metal
{

/// \class RenderSystem
///     Rendering system abstraction based upon the Apple Metal graphics API.
class RenderSystem
{
public:
    using Window = macos::RenderWindow; ///< Associated platform render window type.
    using RenderWindow = Window;        ///< Alias for the associated platform render window type.
    using Adapter = metal::Adapter;     ///< Associated graphics hardware adapter type.

    /// Default constructor.
    RenderSystem() = default;

    RenderSystem(RenderSystem const&) = delete;
    RenderSystem& operator=(RenderSystem const&) = delete;

    RenderSystem(RenderSystem&&) = default;
    RenderSystem& operator=(RenderSystem&&) = default;

    /// Get the name of the underlying graphic API.
    [[nodiscard]] static constexpr auto getGraphicsApi() noexcept -> std::string_view;

    /// Get the description of the underlying graphic API.
    [[nodiscard]] static constexpr auto getGraphicsApiDescription() noexcept -> std::string_view;

    /// Enumerate available Metal adapters before constructing a RenderSystem.
    [[nodiscard]] static auto enumerateAdapters() -> AdapterList { return metal::enumerateAdapters(); }

    /// Ensures the given macOS platform window is backed by a CAMetalLayer configured for Metal rendering.
    /// \param[in,out] window
    ///     The common macOS platform render window to attach a Metal layer to.
    /// \return
    ///     An expected containing the CAMetalLayer* handle, or an error message if configuration failed.
    [[nodiscard]] static auto attachMetalLayer(Window& window) -> conf::exp::expected<Window::MetalLayerHandle, std::string>;

private:
    class Implementation;
};

constexpr auto RenderSystem::getGraphicsApi() noexcept -> std::string_view
{
    return "Metal";
}

constexpr auto RenderSystem::getGraphicsApiDescription() noexcept -> std::string_view
{
    return "Apple Metal API: Low-overhead, high-performance hardware-accelerated 3D graphics for macOS.";
}

} // namespace morpheus::gfx::metal
