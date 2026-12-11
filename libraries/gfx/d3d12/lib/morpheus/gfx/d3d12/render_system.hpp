#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/d3d12/adapter.hpp>
#include <morpheus/gfx/d3d12/prerequisites.hpp>
#include <morpheus/gfx/d3d12/render_window.hpp>
#include <morpheus/gfx/d3d12/types.hpp>
#include <morpheus/gfx/platform/render_system.hpp>

#include <string>
#include <string_view>

namespace morpheus::gfx::d3d12
{

/// \class RenderSystem
///     Rendering system abstraction based upon the Microsoft DirectX 12 API.
class RenderSystem : public gfx::RenderSystem
{
public:
    using Window = d3d12::RenderWindow;
    using RenderWindow = Window;
    using Adapter = d3d12::Adapter;

    RenderSystem(RenderSystem const&) = delete;
    auto operator=(RenderSystem const&) -> RenderSystem& = delete;

    RenderSystem(RenderSystem&&) noexcept = default;
    auto operator=(RenderSystem&& rhs) noexcept -> RenderSystem&;

    ~RenderSystem() noexcept = default;

    /// Get the name of the underlying graphic API.
    [[nodiscard]] static constexpr auto getGraphicsApi() noexcept -> std::string_view;

    /// Get the description of the underlying graphic API.
    [[nodiscard]] static constexpr auto getGraphicsApiDescription() noexcept -> std::string_view;

    /// Enumerate available DirectX 12 adapters before constructing a RenderSystem.
    [[nodiscard]] static auto enumerateAdapters() -> concurrency::Generator<Adapter> { return d3d12::enumerateAdapters(); }

    /// Creates the D3D12 render system using the default DirectX 12 adapter (falling back to WARP if needed).
    [[nodiscard]] static auto create() -> conf::exp::expected<RenderSystem, std::string>;

    /// Creates the D3D12 render system on the specified graphics adapter.
    /// \param[in] adapter
    ///     The graphics adapter to create the device on.
    [[nodiscard]] static auto create(Adapter const& adapter) -> conf::exp::expected<RenderSystem, std::string>;

    /// Creates a DirectX 12 render window backed by a Win32 platform window and DXGI flip-model swap chain.
    /// \param[in] config
    ///     The settings to configure the window with.
    /// \return
    ///     An expected containing the newly created render window, or an error message on failure.
    [[nodiscard]] auto createWindow(Window::Config const& config = {}) const -> Window::Expected;

    /// Creates a DirectX 12 render window with explicit DXGI swap chain options.
    /// \param[in] config
    ///     The settings to configure the window with.
    /// \param[in] swapChainOptions
    ///     Options controlling swap chain buffer count, pixel format, vsync, and tearing support.
    /// \return
    ///     An expected containing the newly created render window, or an error message on failure.
    [[nodiscard]] auto createWindow(Window::Config const& config, Window::SwapChainOptions const& swapChainOptions) const -> Window::Expected;

    /// Creates a DirectX 12 render window attached to an externally owned Win32 HWND handle.
    /// \note The caller retains ownership of the external Win32 handle.
    /// \param[in] handle
    ///     Existing Win32 HWND handle.
    /// \param[in] config
    ///     Optional settings supplying defaults such as colour depth.
    /// \return
    ///     An expected containing the wrapped render window, or an error message on failure.
    [[nodiscard]] auto createWindow(Window::WindowHandle handle, Window::Config const& config = {}) const -> Window::Expected;

    /// Creates a DirectX 12 render window attached to an externally owned Win32 HWND handle with explicit DXGI swap chain options.
    /// \note The caller retains ownership of the external Win32 handle.
    /// \param[in] handle
    ///     Existing Win32 HWND handle.
    /// \param[in] config
    ///     Optional settings supplying defaults such as colour depth.
    /// \param[in] swapChainOptions
    ///     Options controlling swap chain buffer count, pixel format, vsync, and tearing support.
    /// \return
    ///     An expected containing the wrapped render window, or an error message on failure.
    [[nodiscard]] auto createWindow(Window::WindowHandle handle, Window::Config const& config, Window::SwapChainOptions const& swapChainOptions) const
        -> Window::Expected;

    /// Access the underlying DXGI factory (non-owning).
    [[nodiscard]] auto factory() const noexcept -> IDXGIFactory4* { return mFactory.get(); }

    /// Access the underlying DirectX 12 device (non-owning).
    [[nodiscard]] auto device() const noexcept -> ID3D12Device* { return mDevice.get(); }

    /// Access the underlying DirectX 12 direct command queue (non-owning).
    [[nodiscard]] auto commandQueue() const noexcept -> ID3D12CommandQueue* { return mCommandQueue.get(); }

private:
    explicit RenderSystem(DXGIFactory4 factory, D3D12Device device, D3D12CommandQueue commandQueue) noexcept;

    // Declaration order guarantees reverse-order teardown: command queue -> device -> DXGI factory.
    DXGIFactory4 mFactory;
    D3D12Device mDevice;
    D3D12CommandQueue mCommandQueue;
};

constexpr auto RenderSystem::getGraphicsApi() noexcept -> std::string_view
{
    return "Direct X 12";
}

constexpr auto RenderSystem::getGraphicsApiDescription() noexcept -> std::string_view
{
    return "DirectX 12: Microsoft low-level 3D graphics API optimized for Windows systems.";
}

} // namespace morpheus::gfx::d3d12
