#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/gl4/xgl/context.hpp>
#include <morpheus/gfx/platform/x11/render_window.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace morpheus::gfx::gl4::xgl
{

/// \class RenderWindow
///     A specialisation of the render window for Linux combining an X11 platform window with an XGL OpenGL context.
/// \par Moved-from state
///     A moved-from RenderWindow transfers ownership of both its underlying X11 platform window and XGL OpenGL
///     context, remaining in a safe empty state where member functions no-op or return neutral defaults.
class RenderWindow
{
public:
    using DisplayHandle = gfx::x11::Display*;
    using WindowHandle = gfx::x11::RenderWindow::WindowHandle;
    using Config = gfx::x11::RenderWindow::Config;
    using Expected = conf::exp::expected<RenderWindow, std::string>;

    explicit RenderWindow(RenderWindow const&) = delete;
    auto operator=(RenderWindow const&) -> RenderWindow& = delete;

    explicit RenderWindow(RenderWindow&&) noexcept = default;
    auto operator=(RenderWindow&& rhs) noexcept -> RenderWindow&;

    ~RenderWindow() = default;

    /// Creates a render window with an attached OpenGL 4 context derived from the window configuration.
    /// \param[in] config
    ///     The settings to configure the X11 window and default GLX framebuffer attributes with.
    /// \param[in] contextAttributes
    ///     OpenGL version, profile, and creation flags passed to glXCreateContextAttribsARB.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto create(Config const& config = Config{}, Context::Attributes const& contextAttributes = {}) -> Expected;

    /// Creates a render window with an attached OpenGL context using explicit GLX FBConfig attributes.
    /// \param[in] config
    ///     The settings to configure the underlying X11 window with.
    /// \param[in] fbAttributes
    ///     Explicit GLX framebuffer configuration key-value pairs (None termination is ensured automatically if omitted).
    /// \param[in] contextAttributes
    ///     OpenGL version, profile, and creation flags passed to glXCreateContextAttribsARB.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto
    create(Config const& config, std::span<Context::PixelFormatAttribute const> fbAttributes, Context::Attributes const& contextAttributes = {}) -> Expected;

    /// Creates a render window attached to an externally owned X11 window handle using an internal display connection.
    /// \note The caller retains ownership of \p window and must keep it alive for the lifetime of this RenderWindow.
    /// \param[in] window
    ///     Existing X11 window handle (XID) to attach the OpenGL context to.
    /// \param[in] config
    ///     Optional configuration supplying framebuffer defaults such as colour depth.
    /// \param[in] contextAttributes
    ///     OpenGL version, profile, and creation flags passed to glXCreateContextAttribsARB.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto attach(WindowHandle window, Config const& config = Config{}, Context::Attributes const& contextAttributes = {}) -> Expected;

    /// Creates a render window attached to an externally owned X11 window handle using explicit GLX FBConfig attributes.
    /// \note The caller retains ownership of \p window and must keep it alive for the lifetime of this RenderWindow.
    /// \param[in] window
    ///     Existing X11 window handle (XID) to attach the OpenGL context to.
    /// \param[in] fbAttributes
    ///     Explicit GLX framebuffer configuration key-value pairs (None termination is ensured automatically if omitted).
    /// \param[in] contextAttributes
    ///     OpenGL version, profile, and creation flags passed to glXCreateContextAttribsARB.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto
    attach(WindowHandle window, std::span<Context::PixelFormatAttribute const> fbAttributes, Context::Attributes const& contextAttributes = {}) -> Expected;

    /// Creates a render window attached to an existing X11 display connection and window handle.
    /// \note The caller retains ownership of both \p display and \p window and must keep them alive for the lifetime of this RenderWindow.
    /// \param[in] display
    ///     Active X11 display connection owning \p window.
    /// \param[in] window
    ///     Existing X11 window handle to attach the OpenGL context to.
    /// \param[in] config
    ///     Optional configuration supplying framebuffer defaults such as colour depth.
    /// \param[in] contextAttributes
    ///     OpenGL version, profile, and creation flags passed to glXCreateContextAttribsARB.
    /// \param[in] shareContext
    ///     Optional existing GLX context created on \p display to share OpenGL resources with.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto attach(DisplayHandle display,
                                     WindowHandle window,
                                     Config const& config = Config{},
                                     Context::Attributes const& contextAttributes = {},
                                     Context::GLContextHandle shareContext = nullptr) -> Expected;

    /// Creates a render window attached to an existing X11 display connection and window handle using explicit GLX FBConfig attributes.
    /// \note The caller retains ownership of both \p display and \p window and must keep them alive for the lifetime of this RenderWindow.
    /// \param[in] display
    ///     Active X11 display connection owning \p window.
    /// \param[in] window
    ///     Existing X11 window handle to attach the OpenGL context to.
    /// \param[in] fbAttributes
    ///     Explicit GLX framebuffer configuration key-value pairs (None termination is ensured automatically if omitted).
    /// \param[in] contextAttributes
    ///     OpenGL version, profile, and creation flags passed to glXCreateContextAttribsARB.
    /// \param[in] shareContext
    ///     Optional existing GLX context created on \p display to share OpenGL resources with.
    /// \return
    ///     An expected containing the newly created render window, or an error message if creation failed.
    [[nodiscard]] static auto attach(DisplayHandle display,
                                     WindowHandle window,
                                     std::span<Context::PixelFormatAttribute const> fbAttributes,
                                     Context::Attributes const& contextAttributes = {},
                                     Context::GLContextHandle shareContext = nullptr) -> Expected;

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

    /// \copydoc gfx::x11::RenderWindow::backingScaleFactor()
    [[nodiscard]] auto backingScaleFactor() const noexcept -> double { return mWindow.backingScaleFactor(); }

    /// \copydoc gfx::x11::RenderWindow::drawableWidth()
    [[nodiscard]] auto drawableWidth() const noexcept -> std::uint32_t { return mWindow.drawableWidth(); }

    /// \copydoc gfx::x11::RenderWindow::drawableHeight()
    [[nodiscard]] auto drawableHeight() const noexcept -> std::uint32_t { return mWindow.drawableHeight(); }

    /// Brings the window to the front and makes it visible.
    auto show() -> void { mWindow.show(); }

    /// Synchronises stored dimensions with the underlying X11 window.
    auto resize() -> void;

    /// \copydoc gfx::x11::RenderWindow::close()
    auto close() noexcept -> void { mWindow.close(); }

    /// \copydoc gfx::x11::RenderWindow::onNativeWindowDestroyed()
    auto onNativeWindowDestroyed() noexcept -> void { mWindow.onNativeWindowDestroyed(); }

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

    /// Access the underlying X11 window handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return mWindow.getHandle(); }

    /// Access the underlying X11 display connection.
    [[nodiscard]] auto getDisplay() const noexcept -> DisplayHandle { return mWindow.getDisplay(); }

    /// Access the underlying XGL OpenGL context.
    [[nodiscard]] auto context() noexcept -> Context& { return mContext; }

    /// Access the underlying XGL OpenGL context (const).
    [[nodiscard]] auto context() const noexcept -> Context const& { return mContext; }

private:
    [[nodiscard]] static auto attachContext(gfx::x11::RenderWindow&& window,
                                            std::span<Context::PixelFormatAttribute const> fbAttributes,
                                            Context::Attributes const& contextAttributes,
                                            Context::GLContextHandle shareContext,
                                            bool allowRelaxedFallback = false) -> Expected;

    explicit RenderWindow(gfx::x11::RenderWindow&& window, Context&& context) noexcept;

    gfx::x11::RenderWindow mWindow;
    Context mContext;
};

} // namespace morpheus::gfx::gl4::xgl
