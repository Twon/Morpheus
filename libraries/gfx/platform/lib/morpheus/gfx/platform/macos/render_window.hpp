#pragma once

#include <morpheus/core/base/prerequisites.hpp>
#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/platform/render_window.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace morpheus::gfx::macos
{

/*! \class RenderWindow
        A specialisation of the render window for the MacOS platform based on the Cocoa API.
        Provides common Cocoa window/view lifecycle, HiDPI backing metrics, and optional
        CAMetalLayer backing shared across Metal, Vulkan (MoltenVK), and OpenGL (AGL).
    \par Moved-from state
        A moved-from RenderWindow relinquishes ownership of its Cocoa handle (`mHandle == nullptr`).
        All member functions guard against a null handle so that moved-from instances safely no-op
        or return neutral defaults (and `ensureMetalLayer()` returns an unexpected error).
 */
class RenderWindow : protected gfx::RenderWindow
{
public:
    using WindowHandle = void*;     ///< Opaque Cocoa NSWindow* or NSView* handle.
    using ViewHandle = void*;       ///< Opaque Cocoa NSView* handle.
    using MetalLayerHandle = void*; ///< Opaque QuartzCore CAMetalLayer* handle.
    using Config = gfx::RenderWindow::Config;
    using Expected = conf::exp::expected<RenderWindow, std::string>;

    explicit RenderWindow(RenderWindow const&) = delete;
    RenderWindow& operator=(RenderWindow const&) = delete;

    /// Move constructor transfers window handle ownership.
    explicit RenderWindow(RenderWindow&&) noexcept;
    /// Move assignment operator transfers window handle ownership.
    RenderWindow& operator=(RenderWindow&&) noexcept;

    ~RenderWindow();

    /// Creates a Cocoa render window without blocking on the application event loop.
    /// \param[in] config
    ///     The settings to configure the window with.
    /// \return
    ///     An expected containing the newly created window, or an error message if creation failed.
    [[nodiscard]] static auto create(Config const& config = Config{}) -> Expected;

    /// Wraps an existing Cocoa NSWindow* or NSView* handle without taking ownership.
    /// \param[in] window
    ///     Existing Cocoa NSWindow* or NSView* handle.
    /// \param[in] config
    ///     Optional configuration supplying defaults such as colour depth.
    /// \return
    ///     An expected containing the wrapped render window, or an error message if the handle is invalid.
    [[nodiscard]] static auto attach(WindowHandle const window, Config const& config = Config{}) -> Expected;

    /// \copydoc gfx::RenderWindow::name()
    [[nodiscard]] auto name() const noexcept -> std::string const& { return gfx::RenderWindow::name(); }

    //! The width in pixels of the render target.
    [[nodiscard]] std::uint16_t width() const noexcept { return gfx::RenderTarget::width(); }

    //! The height in pixels of the render target.
    [[nodiscard]] std::uint16_t height() const noexcept { return gfx::RenderTarget::height(); }

    //! The colour depth of the pixels of the render target.
    [[nodiscard]] std::uint16_t colourDepth() const noexcept { return gfx::RenderTarget::colourDepth(); }

    /// \copydoc gfx::RenderWindow::startX()
    [[nodiscard]] std::uint16_t startX() const noexcept { return gfx::RenderWindow::startX(); }

    /// \copydoc gfx::RenderWindow::startY()
    [[nodiscard]] std::uint16_t startY() const noexcept { return gfx::RenderWindow::startY(); }

    /// \copydoc gfx::RenderWindow::refreshRate()
    [[nodiscard]] std::uint16_t refreshRate() const noexcept { return gfx::RenderWindow::refreshRate(); }

    //    bool isHidden() const noexcept
    //    bool isFocus() const noexcept

    /// \copydoc gfx::RenderWindow::fullScreen()
    [[nodiscard]] bool fullScreen() const noexcept { return gfx::RenderWindow::fullScreen(); }

    /// \copydoc gfx::RenderWindow::monitor()
    [[nodiscard]] auto monitor() const noexcept -> std::optional<Monitor> const& { return gfx::RenderWindow::monitor(); }

    [[nodiscard]] bool visible() const noexcept;

    /// Does the window have focus?
    [[nodiscard]] bool hasFocus() const;

    /// Query the HiDPI backing scale factor for the window or its hosting screen (defaults to 1.0).
    [[nodiscard]] auto backingScaleFactor() const noexcept -> double;

    /// Query the drawable pixel width accounting for the backing scale factor.
    [[nodiscard]] auto drawableWidth() const noexcept -> std::uint32_t;

    /// Query the drawable pixel height accounting for the backing scale factor.
    [[nodiscard]] auto drawableHeight() const noexcept -> std::uint32_t;

    //    void isHidden(bool const hidden) const noexcept
    //    void isFocus(bool const focus) const noexcept
    //    void isVisible(bool const visible) const noexcept

    void show();

    void resize();

    /// Completes a close request for this window.
    /// \details
    ///     For owned windows created via create(), closes and releases the underlying Cocoa NSWindow
    ///     immediately and clears the handle so teardown does not repeat destruction.
    ///     For externally attached windows created via attach(), this is a no-op so the
    ///     caller's borrowed handle remains intact.
    void close() noexcept;

    /// Queries whether this window currently owns its underlying Cocoa NSWindow handle.
    [[nodiscard]] auto ownsHandle() const noexcept -> bool { return mOwnsHandle && mHandle != nullptr; }

    /// Access the underlying OS Window handle (NSWindow* or wrapped NSView*).
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return mHandle; }

    /// Access the underlying Cocoa NSView* backing this window (contentView for NSWindow, or the wrapped NSView).
    [[nodiscard]] auto getViewHandle() const noexcept -> ViewHandle;

    /// Ensures the underlying NSView is backed by a QuartzCore CAMetalLayer configured for Metal or Vulkan (MoltenVK),
    /// synchronising its contentsScale and drawableSize with the current view bounds and backing scale factor.
    /// \return
    ///     An expected containing the CAMetalLayer* handle, or an error message if the window has no valid view.
    [[nodiscard]] auto ensureMetalLayer() -> conf::exp::expected<MetalLayerHandle, std::string>;

    /// Access the attached CAMetalLayer* handle if one has already been configured on the underlying NSView, or nullptr otherwise.
    [[nodiscard]] auto getMetalLayer() const noexcept -> MetalLayerHandle;

private:
    explicit RenderWindow(Config const& config, WindowHandle handle, bool ownsHandle, std::optional<Monitor> monitor, std::uint16_t refreshRate) noexcept;

    void releaseHandle() noexcept;

    WindowHandle mHandle = nullptr;
    bool mOwnsHandle = false;

    // Should we use a Windows controller subclass to enable unit testing?
    // https://eschatologist.net/blog/?p=10
};

/// Resolves a Cocoa NSWindow* or NSView* handle to its target NSView* (the window's contentView, or the view itself).
/// \param[in] handle
///     Opaque Cocoa NSWindow* or NSView* handle.
/// \return
///     An expected containing the resolved NSView* handle, or an error message if the handle is null, invalid, or has no content view.
[[nodiscard]] auto resolveViewHandle(RenderWindow::WindowHandle handle) -> conf::exp::expected<RenderWindow::ViewHandle, std::string>;

/// Extracts the platform display pointer for a window (unused on macOS).
template <typename Window>
[[nodiscard]] constexpr auto getNativeDisplay(Window const& /*window*/) noexcept -> void*
{
    return nullptr;
}

} // namespace morpheus::gfx::macos
