#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/platform/render_window.hpp>
#include <morpheus/gfx/platform/x11/primitives.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace morpheus::gfx::x11
{

/*! \class RenderWindow
        A specialisation of the render window for the x11 platform on Linux.
    \par Moved-from state
        A moved-from RenderWindow relinquishes ownership of its X11 display and window handles.
        All member functions guard against a null display or zero window handle so that moved-from
        instances safely no-op or return neutral defaults.
 */
// LCOV_EXCL_START
class RenderWindow : protected gfx::RenderWindow
{
public:
    using WindowHandle = Window;
    using Config = gfx::RenderWindow::Config;
    using Expected = conf::exp::expected<RenderWindow, std::string>;

    // explicit RenderWindow(Config const& config = Config{});

    explicit RenderWindow(RenderWindow const&) = delete;
    RenderWindow& operator=(RenderWindow const&) = delete;

    explicit RenderWindow(RenderWindow&&) noexcept;
    RenderWindow& operator=(RenderWindow&&) noexcept;

    ~RenderWindow() = default;

    /// Creates an X11 render window owning its display connection and window handle.
    /// \param[in] config
    ///     The settings to configure the window with.
    /// \return
    ///     An expected containing the newly created window, or an error message if creation failed.
    [[nodiscard]] static auto create(Config const& config = Config{}) -> Expected;

    /// Wraps an existing X11 Window handle without taking ownership of the window.
    /// Opens an internal X11 display connection owned by this RenderWindow to query and interact with the window.
    /// \param[in] window
    ///     Existing X11 Window handle (XID).
    /// \param[in] config
    ///     Optional configuration supplying defaults such as colour depth.
    /// \return
    ///     An expected containing the wrapped render window, or an error message if the handle is invalid.
    [[nodiscard]] static auto attach(WindowHandle window, Config const& config = Config{}) -> Expected;

    /// Creates an X11 render window on an existing owned display connection using a specific X11 visual.
    /// \param[in] display
    ///     Owned X11 display connection to create the window on.
    /// \param[in] config
    ///     The settings to configure the window with.
    /// \param[in] screen
    ///     X11 screen index associated with \p visualId.
    /// \param[in] visualId
    ///     X11 visual identifier (for example, selected from a GLX framebuffer configuration).
    /// \return
    ///     An expected containing the newly created window, or an error message if creation failed.
    [[nodiscard]] static auto create(DisplayPtr&& display, Config const& config, int screen, VisualID visualId) -> Expected;

    /// Wraps an existing X11 display connection and window handle without taking ownership.
    /// \note The caller retains ownership of both \p display and \p window and must keep them alive for the lifetime of this RenderWindow.
    /// \param[in] display
    ///     Active X11 display connection owning \p window.
    /// \param[in] window
    ///     Existing X11 window handle.
    /// \param[in] config
    ///     Optional configuration supplying defaults such as colour depth.
    /// \return
    ///     An expected containing the wrapped render window, or an error message if the handles are invalid.
    [[nodiscard]] static auto attach(Display* display, WindowHandle window, Config const& config = Config{}) -> Expected;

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

    /// Queries if the window is visible.
    [[nodiscard]] bool visible() const noexcept;

    /// Queries if the window currently has input focus.
    [[nodiscard]] bool hasFocus() const noexcept;

    /// Query the HiDPI backing scale factor for the window (defaults to 1.0).
    [[nodiscard]] auto backingScaleFactor() const noexcept -> double { return 1.0; }

    /// Query the drawable pixel width of the window.
    [[nodiscard]] auto drawableWidth() const noexcept -> std::uint32_t { return hasValidNativeWindow() ? static_cast<std::uint32_t>(width()) : 0u; }

    /// Query the drawable pixel height of the window.
    [[nodiscard]] auto drawableHeight() const noexcept -> std::uint32_t { return hasValidNativeWindow() ? static_cast<std::uint32_t>(height()) : 0u; }

    /// Brings the window to the front and makes it visible.
    void show();

    /// Synchronises stored dimensions with the underlying X11 window.
    void resize();

    /// Completes a close request for this window.
    /// \details
    ///     For owned windows created via create(), destroys the underlying X11 window handle
    ///     immediately and clears the handle so teardown does not repeat destruction, while
    ///     keeping the X11 display connection open for the lifetime of this RenderWindow.
    ///     For externally attached windows created via attach(), this is a no-op so the
    ///     caller's borrowed handle remains intact.
    void close() noexcept;

    /// Notifies this window that its native X11 window handle has already been destroyed
    /// externally (for example upon receiving DestroyNotify), releasing ownership of the
    /// destroyed handle without invoking XDestroyWindow. No-op for externally attached windows.
    void onNativeWindowDestroyed() noexcept;

    /// Queries whether this window currently owns its underlying X11 window handle.
    [[nodiscard]] auto ownsHandle() const noexcept -> bool { return mOwnedWindow.allocated(); }

    /// Access the underlying X11 window handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return hasValidNativeWindow() ? mWindowHandle : WindowHandle{}; }

    /// Access the underlying X11 display connection.
    [[nodiscard]] auto getDisplay() const noexcept -> Display* { return mDisplay; }

    //    void isHidden(bool const hidden) const noexcept
    //    void isFocus(bool const focus) const noexcept
    //    void isVisible(bool const visible) const noexcept

    //    void resize();

private:
    explicit RenderWindow(Config const& config, DisplayPtr&& display, WindowPtr&& window);
    explicit RenderWindow(Config const& config, DisplayPtr&& display, ColormapPtr&& colormap, WindowPtr&& window);
    explicit RenderWindow(Config const& config, DisplayPtr&& display, WindowHandle window);
    explicit RenderWindow(Config const& config, Display* display, WindowHandle window);

    /// Queries whether this window currently refers to both a live X11 display connection and a valid window handle.
    /// \details
    ///     Moved-from RenderWindow instances clear both `mDisplay` (`nullptr`) and `mWindowHandle` (`0`),
    ///     so member functions must verify both handles before invoking Xlib APIs to safely no-op or return
    ///     neutral defaults instead of dereferencing a null display or passing an invalid window ID.
    /// \return `true` if both the X11 display connection and window handle are valid; `false` otherwise.
    [[nodiscard]] auto hasValidNativeWindow() const noexcept -> bool { return mDisplay != nullptr && mWindowHandle != WindowHandle{}; }

    Display* mDisplay = nullptr;  ///< Active X11 display connection (owned or external).
    WindowHandle mWindowHandle{}; ///< Active X11 window handle (owned or external).
    DisplayPtr mOwnedDisplay;     ///< Owned X11 display connection (destroyed last).
    ColormapPtr mOwnedColormap;   ///< Owned X11 colormap handle (destroyed after window, before display).
    WindowPtr mOwnedWindow;       ///< Owned X11 window handle (destroyed first).
};

/// Extracts the X11 display connection pointer for \p window if exposed, or nullptr otherwise.
template <typename Window>
[[nodiscard]] auto getNativeDisplay(Window const& window) noexcept -> void*
{
    if constexpr (requires { window.getDisplay(); })
    {
        return static_cast<void*>(window.getDisplay());
    }
    return nullptr;
}
// LCOV_EXCL_STOP

} // namespace morpheus::gfx::x11
