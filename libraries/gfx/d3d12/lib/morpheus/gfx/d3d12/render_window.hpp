#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/d3d12/detail/render_window.hpp>
#include <morpheus/gfx/d3d12/prerequisites.hpp>
#include <morpheus/gfx/d3d12/types.hpp>
#include <morpheus/gfx/platform/win32/render_window.hpp>

#include <wil/resource.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace morpheus::gfx::d3d12
{

/// \class RenderWindow
///     A specialisation of the render window for the Microsoft DirectX 12 graphics API,
///     combining a Win32 platform window with an internally managed DXGI flip-model swap chain
///     and GPU presentation fence.
/// \par Moved-from state
///     A moved-from RenderWindow transfers ownership of both its underlying Win32 platform window and DirectX 12
///     swap chain resources, remaining in a safe empty state where query and control methods no-op or return
///     neutral defaults.
class RenderWindow
{
public:
    using WindowHandle = gfx::win32::RenderWindow::WindowHandle;
    using Config = gfx::win32::RenderWindow::Config;
    using SwapChainOptions = detail::SwapChainOptions;
    using Expected = conf::exp::expected<RenderWindow, std::string>;

    explicit RenderWindow(RenderWindow const&) = delete;
    auto operator=(RenderWindow const&) -> RenderWindow& = delete;

    explicit RenderWindow(RenderWindow&& rhs) noexcept;
    auto operator=(RenderWindow&& rhs) noexcept -> RenderWindow&;

    ~RenderWindow() noexcept;

    /// Creates a DirectX 12 render window backed by a newly created Win32 window and DXGI flip-model swap chain.
    /// \param[in] factory
    ///     Active DXGI factory used to create the swap chain and query tearing support.
    /// \param[in] device
    ///     Active DirectX 12 device used to create the GPU synchronisation fence.
    /// \param[in] commandQueue
    ///     Direct DirectX 12 command queue bound to the swap chain for presentation.
    /// \param[in] config
    ///     The settings to configure the underlying Win32 window with.
    /// \param[in] swapChainOptions
    ///     Options controlling swap chain buffer count, format, scaling, vsync, and tearing support.
    /// \return
    ///     An expected containing the newly created DirectX 12 render window, or an error message if creation failed.
    [[nodiscard]] static auto create(IDXGIFactory4* factory,
                                     ID3D12Device* device,
                                     ID3D12CommandQueue* commandQueue,
                                     Config const& config = Config{},
                                     SwapChainOptions const& swapChainOptions = SwapChainOptions{}) -> Expected;

    /// Wraps an existing externally owned Win32 HWND handle with a DXGI flip-model swap chain and GPU presentation fence.
    /// \note The caller retains ownership of the external Win32 handle.
    /// \param[in] factory
    ///     Active DXGI factory used to create the swap chain and query tearing support.
    /// \param[in] device
    ///     Active DirectX 12 device used to create the GPU synchronisation fence.
    /// \param[in] commandQueue
    ///     Direct DirectX 12 command queue bound to the swap chain for presentation.
    /// \param[in] handle
    ///     Existing Win32 HWND handle to wrap without taking ownership.
    /// \param[in] config
    ///     Optional configuration supplying defaults such as colour depth.
    /// \param[in] swapChainOptions
    ///     Options controlling swap chain buffer count, format, scaling, vsync, and tearing support.
    /// \return
    ///     An expected containing the wrapped DirectX 12 render window, or an error message if creation failed.
    [[nodiscard]] static auto attach(IDXGIFactory4* factory,
                                     ID3D12Device* device,
                                     ID3D12CommandQueue* commandQueue,
                                     WindowHandle handle,
                                     Config const& config = Config{},
                                     SwapChainOptions const& swapChainOptions = SwapChainOptions{}) -> Expected;

    /// \copydoc gfx::RenderWindow::name()
    [[nodiscard]] auto name() const noexcept -> std::string const& { return mWindow.name(); }

    /// \copydoc gfx::RenderTarget::width()
    [[nodiscard]] auto width() const noexcept -> std::uint16_t { return mWindow.width(); }

    /// \copydoc gfx::RenderTarget::height()
    [[nodiscard]] auto height() const noexcept -> std::uint16_t { return mWindow.height(); }

    /// \copydoc gfx::RenderTarget::colourDepth()
    [[nodiscard]] auto colourDepth() const noexcept -> std::uint16_t { return mWindow.colourDepth(); }

    /// \copydoc gfx::RenderWindow::startX()
    [[nodiscard]] auto startX() const noexcept -> std::uint16_t { return mWindow.startX(); }

    /// \copydoc gfx::RenderWindow::startY()
    [[nodiscard]] auto startY() const noexcept -> std::uint16_t { return mWindow.startY(); }

    /// \copydoc gfx::RenderWindow::refreshRate()
    [[nodiscard]] auto refreshRate() const noexcept -> std::uint16_t { return mWindow.refreshRate(); }

    /// \copydoc gfx::RenderWindow::fullScreen()
    [[nodiscard]] auto fullScreen() const noexcept -> bool { return mWindow.fullScreen(); }

    /// \copydoc gfx::RenderWindow::monitor()
    [[nodiscard]] auto monitor() const noexcept -> std::optional<Monitor> const& { return mWindow.monitor(); }

    /// Queries whether the window is currently visible.
    [[nodiscard]] auto visible() const noexcept -> bool { return mWindow.visible(); }

    /// Queries whether the window currently has input focus.
    [[nodiscard]] auto hasFocus() const noexcept -> bool { return mWindow.hasFocus(); }

    /// \copydoc gfx::win32::RenderWindow::backingScaleFactor()
    [[nodiscard]] auto backingScaleFactor() const noexcept -> double { return mWindow.backingScaleFactor(); }

    /// \copydoc gfx::win32::RenderWindow::drawableWidth()
    [[nodiscard]] auto drawableWidth() const noexcept -> std::uint32_t { return mWindow.drawableWidth(); }

    /// \copydoc gfx::win32::RenderWindow::drawableHeight()
    [[nodiscard]] auto drawableHeight() const noexcept -> std::uint32_t { return mWindow.drawableHeight(); }

    /// Brings the window to the front and makes it visible.
    auto show() -> void { mWindow.show(); }

    /// Synchronises stored dimensions with the underlying Win32 window and resizes the DXGI swap chain buffers.
    auto resize() -> void;

    /// Completes a close request for this window.
    /// \details
    ///     For owned windows, drains pending GPU work, exits fullscreen if active, and releases all
    ///     D3D12/DXGI swap chain resources before destroying the underlying Win32 HWND.
    ///     For externally attached windows, this is a no-op so both the borrowed HWND and swap chain
    ///     remain intact.
    auto close() noexcept -> void;

    /// Access the underlying Win32 window handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return mWindow.getHandle(); }

    /// Access the initiating Win32 module instance handle.
    [[nodiscard]] auto getInstance() const noexcept -> HINSTANCE { return mWindow.getInstance(); }

    /// Presents the current back buffer to the window according to the configured VSync and tearing settings.
    [[nodiscard]] auto present() -> conf::exp::expected<void, std::string>;

    /// Explicitly waits for the GPU command queue and resizes the DXGI swap chain buffers to the requested pixel dimensions.
    [[nodiscard]] auto resizeSwapChain(std::uint32_t width, std::uint32_t height) -> conf::exp::expected<void, std::string>;

    /// Blocks until all work submitted to the associated DirectX 12 command queue prior to this call has completed.
    [[nodiscard]] auto waitForGpu() -> conf::exp::expected<void, std::string>;

    /// Enables or disables vertical synchronisation on present.
    auto setVSync(bool const enabled) noexcept -> void { mVSync = enabled; }

    /// Queries whether vertical synchronisation is currently enabled.
    [[nodiscard]] auto vsync() const noexcept -> bool { return mVSync; }

    /// Queries whether variable refresh rate / tearing presentation was enabled on this swap chain.
    [[nodiscard]] auto tearingSupported() const noexcept -> bool { return mAllowTearing; }

    /// Queries the index of the swap chain's current back buffer.
    [[nodiscard]] auto currentBackBufferIndex() const noexcept -> std::uint32_t;

    /// Queries the total number of back buffers managed by the swap chain.
    [[nodiscard]] auto bufferCount() const noexcept -> std::uint32_t { return mBufferCount; }

    /// Queries the DXGI pixel format of the swap chain back buffers.
    [[nodiscard]] auto format() const noexcept -> DXGI_FORMAT { return mFormat; }

    /// Queries the current pixel width of the DXGI swap chain back buffers.
    [[nodiscard]] auto swapChainWidth() const noexcept -> std::uint32_t { return mSwapChainWidth; }

    /// Queries the current pixel height of the DXGI swap chain back buffers.
    [[nodiscard]] auto swapChainHeight() const noexcept -> std::uint32_t { return mSwapChainHeight; }

    /// Access the underlying DXGI swap chain interface (non-owning).
    [[nodiscard]] auto swapChain() const noexcept -> IDXGISwapChain3* { return mSwapChain.get(); }

    /// Access the associated DirectX 12 direct command queue (non-owning).
    [[nodiscard]] auto commandQueue() const noexcept -> ID3D12CommandQueue* { return mCommandQueue.get(); }

    /// Access the swap chain back buffer resource at \p index (non-owning), or nullptr if out of range or moved-from.
    [[nodiscard]] auto backBuffer(std::uint32_t index) const noexcept -> ID3D12Resource*;

    /// Access the currently active swap chain back buffer resource (non-owning), or nullptr if moved-from.
    [[nodiscard]] auto currentBackBuffer() const noexcept -> ID3D12Resource*;

private:
    /// Creates and attaches a DXGI flip-model swap chain, synchronization fence, and back buffers to \p window.
    [[nodiscard]] static auto attachSwapChain(IDXGIFactory4* factory,
                                              ID3D12Device* device,
                                              ID3D12CommandQueue* commandQueue,
                                              gfx::win32::RenderWindow&& window,
                                              Config const& config,
                                              SwapChainOptions const& swapChainOptions) -> Expected;

    explicit RenderWindow(gfx::win32::RenderWindow&& window,
                          D3D12CommandQueue&& commandQueue,
                          wil::unique_handle&& fenceEvent,
                          D3D12Fence&& fence,
                          DXGISwapChain&& swapChain,
                          std::vector<D3D12Resource>&& backBuffers,
                          std::uint32_t swapChainWidth,
                          std::uint32_t swapChainHeight,
                          std::uint32_t bufferCount,
                          DXGI_FORMAT format,
                          UINT swapChainFlags,
                          bool vsync,
                          bool allowTearing) noexcept;

    /// Synchronises the DXGI swap chain buffer dimensions to match the underlying Win32 client area.
    void syncSwapChainToWindow() noexcept;

    /// No-throw GPU fence wait used during teardown, falling back to polling if event registration fails.
    void waitForGpuNoexcept() noexcept;

    /// Drains pending GPU work, exits fullscreen if active, and releases all D3D12/DXGI resources in dependency order.
    void releaseResources() noexcept;

    // Declaration order guarantees reverse-order teardown:
    // back buffers -> swap chain -> fence -> fence event -> command queue -> Win32 HWND.
    gfx::win32::RenderWindow mWindow;
    D3D12CommandQueue mCommandQueue;
    wil::unique_handle mFenceEvent;
    D3D12Fence mFence;
    DXGISwapChain mSwapChain;
    std::vector<D3D12Resource> mBackBuffers;

    std::uint64_t mFenceValue = 0u;
    std::uint32_t mSwapChainWidth = 0u;
    std::uint32_t mSwapChainHeight = 0u;
    std::uint32_t mBufferCount = 0u;
    DXGI_FORMAT mFormat = DXGI_FORMAT_UNKNOWN;
    UINT mSwapChainFlags = 0u;
    bool mVSync = false;
    bool mAllowTearing = false;
};

} // namespace morpheus::gfx::d3d12
