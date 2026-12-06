#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/platform/macos/render_window.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace morpheus::gfx::metal
{

/// \class RenderWindow
///     A specialisation of the render window for the Apple Metal graphics API,
///     combining the common macOS platform Cocoa window with an internally managed CAMetalLayer.
/// \par Moved-from state
///     A moved-from RenderWindow transfers ownership of its underlying macOS platform window and remains
///     in a safe empty state where member functions no-op or return neutral defaults.
class RenderWindow
{
public:
    using WindowHandle = gfx::macos::RenderWindow::WindowHandle;
    using Config = gfx::macos::RenderWindow::Config;
    using Expected = conf::exp::expected<RenderWindow, std::string>;

    explicit RenderWindow(RenderWindow const&) = delete;
    auto operator=(RenderWindow const&) -> RenderWindow& = delete;

    explicit RenderWindow(RenderWindow&&) noexcept = default;
    auto operator=(RenderWindow&&) noexcept -> RenderWindow& = default;

    ~RenderWindow() = default;

    /// Creates a Metal render window backed by a Cocoa window and an internally configured CAMetalLayer.
    /// \param[in] config
    ///     The settings to configure the window with.
    /// \return
    ///     An expected containing the newly created Metal render window, or an error message if creation failed.
    [[nodiscard]] static auto create(Config const& config = Config{}) -> Expected;

    /// Wraps an existing Cocoa NSWindow* or NSView* handle for Metal rendering without taking ownership.
    /// \param[in] handle
    ///     Existing Cocoa NSWindow* or NSView* handle.
    /// \param[in] config
    ///     Optional configuration supplying defaults such as colour depth.
    /// \return
    ///     An expected containing the wrapped Metal render window, or an error message if creation failed.
    [[nodiscard]] static auto create(WindowHandle handle, Config const& config = Config{}) -> Expected;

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
    [[nodiscard]] auto hasFocus() const -> bool { return mWindow.hasFocus(); }

    /// \copydoc gfx::macos::RenderWindow::backingScaleFactor()
    [[nodiscard]] auto backingScaleFactor() const noexcept -> double { return mWindow.backingScaleFactor(); }

    /// \copydoc gfx::macos::RenderWindow::drawableWidth()
    [[nodiscard]] auto drawableWidth() const noexcept -> std::uint32_t { return mWindow.drawableWidth(); }

    /// \copydoc gfx::macos::RenderWindow::drawableHeight()
    [[nodiscard]] auto drawableHeight() const noexcept -> std::uint32_t { return mWindow.drawableHeight(); }

    /// Brings the window to the front and makes it visible.
    auto show() -> void { mWindow.show(); }

    /// Synchronises stored dimensions and the internal CAMetalLayer drawable size with the Cocoa window/view.
    auto resize() -> void { mWindow.resize(); }

    /// Runs the macOS Cocoa application event loop for interactive rendering.
    auto run() -> void { mWindow.run(); }

    /// Access the underlying Cocoa window or view handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return mWindow.getHandle(); }

private:
    explicit RenderWindow(gfx::macos::RenderWindow&& window) noexcept;

    gfx::macos::RenderWindow mWindow;
};

} // namespace morpheus::gfx::metal
