#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/platform/render_window.hpp>
#include <morpheus/gfx/platform/x11/primitives.hpp>

#include <functional>
#include <memory>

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

    // explicit RenderWindow(Config const& config = Config{});

    explicit RenderWindow(RenderWindow const&) = delete;
    RenderWindow& operator=(RenderWindow const&) = delete;

    explicit RenderWindow(RenderWindow&&) noexcept = default;
    RenderWindow& operator=(RenderWindow&&) noexcept;

    ~RenderWindow() = default;

    static conf::exp::expected<RenderWindow, std::string> create(Config const& config);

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

    /// Runs the X11 event loop for interactive rendering.
    void run();

    /// Access the underlying X11 window handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return hasValidNativeWindow() ? mWindow.get() : WindowHandle{}; }

    /// Access the underlying X11 display connection.
    [[nodiscard]] auto getDisplay() const noexcept -> Display* { return mDisplay.get(); }

    //    void isHidden(bool const hidden) const noexcept
    //    void isFocus(bool const focus) const noexcept
    //    void isVisible(bool const visible) const noexcept

    //    void resize();

private:
    explicit RenderWindow(Config const& config, DisplayPtr&& display, WindowPtr&& window);

    /// Queries whether this window currently owns both a live X11 display connection and a valid window handle.
    /// \details
    ///     Moved-from RenderWindow instances relinquish ownership of both `mDisplay` (reset to `nullptr`) and
    ///     `mWindow` (`allocated() == false`), so member functions must verify both handles before invoking
    ///     Xlib APIs to safely no-op or return neutral defaults instead of dereferencing a null display or
    ///     passing an unallocated/zero window ID.
    /// \return `true` if both the X11 display connection and window handle are valid; `false` otherwise.
    [[nodiscard]] auto hasValidNativeWindow() const noexcept -> bool
    {
        return static_cast<bool>(mDisplay) && mWindow.allocated() && mWindow.get() != WindowHandle{};
    }

    /// \struct ReleaseResources
    ///     Allows std::unique_ptr handles to override the expect pointer type and to define a lambda to execute
    ///     clean-up.
    template <typename T>
    struct ReleaseResources
    {
        using pointer = T;
        std::function<void()> releaser;
        void operator()(pointer) { releaser(); }
    };

    /// \typedef ResourceWrapper
    ///     Defines a type for wrapping a resource an calling clean up.
    /// \note
    ///     Depending on the resource definition operator*() and operator->() may not make sense for the type and fail
    ///     to compile. In such cases default to using the get() method instead.
    template <typename T>
    using ResourceWrapper = std::unique_ptr<T, ReleaseResources<T>>;

    //    // Requires std::experimental::unique_resource (or boost scope equivalent)
    DisplayPtr mDisplay;
    WindowPtr mWindow;
};
// LCOV_EXCL_STOP

} // namespace morpheus::gfx::x11
