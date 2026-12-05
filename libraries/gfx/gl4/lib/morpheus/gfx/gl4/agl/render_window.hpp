#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/gl4/agl/context.hpp>
#include <morpheus/gfx/platform/macos/render_window.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace morpheus::gfx::gl4::agl
{

/// \class RenderWindow
///     A specialisation of the render window for the Apple macOS platform combining a Cocoa window with an AGL OpenGL context.
class RenderWindow
{
public:
    using WindowHandle = gfx::macos::RenderWindow::WindowHandle;
    using ViewHandle = gfx::macos::RenderWindow::ViewHandle;
    using Config = gfx::macos::RenderWindow::Config;
    using Expected = conf::exp::expected<RenderWindow, std::string>;

    RenderWindow(RenderWindow const&) = delete;
    auto operator=(RenderWindow const&) -> RenderWindow& = delete;

    RenderWindow(RenderWindow&&) noexcept = default;
    auto operator=(RenderWindow&& rhs) noexcept -> RenderWindow&;

    ~RenderWindow() = default;

    /// Creates a render window with an attached OpenGL 4 Core context derived from the window configuration.
    /// \param[in] config
    ///     The settings to configure the window and default pixel format with.
    /// \param[in] shareContext
    ///     Optional existing CGL context to share OpenGL resources with.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto create(Config const& config = Config{}, CGLContextObj shareContext = nullptr) -> Expected;

    /// Creates a render window with an attached OpenGL context using explicit CGL pixel format attributes.
    /// \param[in] config
    ///     The settings to configure the underlying Cocoa window with.
    /// \param[in] attributes
    ///     Explicit CGL pixel format attributes (null-termination is ensured automatically if omitted).
    /// \param[in] shareContext
    ///     Optional existing CGL context to share OpenGL resources with.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto create(Config const& config, std::span<Context::PixelFormatAttribute const> attributes, CGLContextObj shareContext = nullptr)
        -> Expected;

    /// Creates a render window attached to an existing Cocoa window (NSWindow*) or view (NSView*) handle.
    /// \note The caller retains ownership of the external Cocoa handle.
    /// \param[in] handle
    ///     Existing Cocoa NSWindow* or NSView* handle.
    /// \param[in] config
    ///     Optional configuration supplying pixel format parameters such as colour depth.
    /// \param[in] shareContext
    ///     Optional existing CGL context to share OpenGL resources with.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto create(WindowHandle handle, Config const& config = Config{}, CGLContextObj shareContext = nullptr) -> Expected;

    /// Creates a render window attached to an existing Cocoa window (NSWindow*) or view (NSView*) handle using explicit CGL pixel format attributes.
    /// \note The caller retains ownership of the external Cocoa handle.
    /// \param[in] handle
    ///     Existing Cocoa NSWindow* or NSView* handle.
    /// \param[in] attributes
    ///     Explicit CGL pixel format attributes (null-termination is ensured automatically if omitted).
    /// \param[in] shareContext
    ///     Optional existing CGL context to share OpenGL resources with.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto create(WindowHandle handle, std::span<Context::PixelFormatAttribute const> attributes, CGLContextObj shareContext = nullptr)
        -> Expected;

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

    /// Synchronises stored dimensions with the underlying Cocoa window/view and updates the OpenGL drawable.
    auto resize() -> void;

    /// Swaps the front and back buffers of the attached OpenGL drawable.
    auto swapBuffers() -> void;

    /// Enables or disables vertical synchronisation (swap interval 1 vs 0) on the OpenGL context.
    [[nodiscard]] auto setVSync(bool enabled) -> conf::exp::expected<void, std::string>;

    /// Queries whether vertical synchronisation is currently enabled on the OpenGL context.
    [[nodiscard]] auto vsync() const -> conf::exp::expected<bool, std::string>;

    /// Makes this window's OpenGL context current on the calling thread, returning the previously current context.
    [[nodiscard]] auto makeCurrent() -> Context::Expected { return mContext.enable(); }

    /// Clears the current OpenGL context on the calling thread.
    auto clearCurrent() -> void { mContext.disable(); }

    /// Access the underlying Cocoa window or view handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return mWindow.getHandle(); }

    /// Access the underlying Cocoa NSView* handle.
    [[nodiscard]] auto getViewHandle() const noexcept -> ViewHandle { return mWindow.getViewHandle(); }

    /// Access the underlying macOS platform render window.
    [[nodiscard]] auto platformWindow() noexcept -> gfx::macos::RenderWindow& { return mWindow; }

    /// Access the underlying macOS platform render window (const).
    [[nodiscard]] auto platformWindow() const noexcept -> gfx::macos::RenderWindow const& { return mWindow; }

    /// Access the underlying AGL OpenGL context.
    [[nodiscard]] auto context() noexcept -> Context& { return mContext; }

    /// Access the underlying AGL OpenGL context (const).
    [[nodiscard]] auto context() const noexcept -> Context const& { return mContext; }

private:
    explicit RenderWindow(gfx::macos::RenderWindow window, Context context) noexcept;

    gfx::macos::RenderWindow mWindow;
    Context mContext;
};

} // namespace morpheus::gfx::gl4::agl
