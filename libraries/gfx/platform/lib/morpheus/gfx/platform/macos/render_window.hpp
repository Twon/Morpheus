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
 */
class RenderWindow : protected gfx::RenderWindow
{
public:
    using WindowHandle = void*;
    using Config = gfx::RenderWindow::Config;
    using Expected = conf::exp::expected<RenderWindow, std::string>;

    explicit RenderWindow(Config const& config = Config{});
    explicit RenderWindow(WindowHandle const window);

    RenderWindow(RenderWindow const&) = delete;
    RenderWindow& operator=(RenderWindow const&) = delete;

    /// Move constructor transfers window handle ownership.
    RenderWindow(RenderWindow&&) noexcept;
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
    [[nodiscard]] static auto create(WindowHandle const window, Config const& config = Config{}) -> Expected;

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

    //    void isHidden(bool const hidden) const noexcept
    //    void isFocus(bool const focus) const noexcept
    //    void isVisible(bool const visible) const noexcept

    void show();

    void resize();

    /// Access the underlying OS Window handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return mHandle; }

private:
    explicit RenderWindow(Config const& config, WindowHandle handle, bool ownsHandle, std::optional<Monitor> monitor, std::uint16_t refreshRate) noexcept;

    void releaseHandle() noexcept;

    WindowHandle mHandle = nullptr;
    bool mOwnsHandle = false;

    // Should we use a Windows controller subclass to enable unit testing?
    // https://eschatologist.net/blog/?p=10
};

} // namespace morpheus::gfx::macos
