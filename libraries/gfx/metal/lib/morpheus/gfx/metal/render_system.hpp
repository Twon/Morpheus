#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/metal/adapter.hpp>
#include <morpheus/gfx/metal/render_window.hpp>

#include <string>
#include <string_view>

namespace morpheus::gfx::metal
{

/// \class RenderSystem
///     Rendering system abstraction based upon the Apple Metal graphics API.
class RenderSystem
{
public:
    using Window = metal::RenderWindow; ///< Associated Metal render window type.
    using RenderWindow = Window;        ///< Alias for the associated Metal render window type.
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

    /// Creates a Metal render system.
    /// \return An expected containing the created Metal render system, or an error message if creation failed.
    [[nodiscard]] static auto create() -> conf::exp::expected<RenderSystem, std::string>;

    /// Creates a Metal render window backed by the common macOS platform window.
    /// \param[in] config
    ///     The settings to configure the window with.
    /// \return
    ///     An expected containing the newly created Metal render window, or an error message if creation failed.
    [[nodiscard]] auto createWindow(Window::Config const& config = {}) const -> Window::Expected;

    /// Creates a Metal render window attached to an externally owned Cocoa NSWindow* or NSView* handle.
    /// \note The caller retains ownership of the external Cocoa handle.
    /// \param[in] handle
    ///     Existing Cocoa NSWindow* or NSView* handle.
    /// \param[in] config
    ///     Optional settings supplying defaults such as colour depth.
    /// \return
    ///     An expected containing the wrapped Metal render window, or an error message if creation failed.
    [[nodiscard]] auto createWindow(Window::WindowHandle handle, Window::Config const& config = {}) const -> Window::Expected;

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
