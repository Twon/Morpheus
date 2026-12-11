#pragma once

#include <morpheus/core/base/prerequisites.hpp>
#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/gl4/wgl/context.hpp>
#include <morpheus/gfx/platform/win32/render_window.hpp>

#include <wil/resource.h>

#include <optional>
#include <string>

namespace morpheus::gfx::gl4::wgl
{

/// \class RenderWindow
///     A specialisation of the render window for the Windows platform based on the Win32 API.
/// \par Moved-from state
///     A moved-from RenderWindow transfers ownership of both its underlying Win32 platform window and WGL OpenGL
///     context, remaining in a safe empty state where member functions no-op or return neutral defaults.
class RenderWindow
{
public:
    using WindowHandle = HWND;
    using Config = gfx::win32::RenderWindow::Config;
    using Expected = conf::exp::expected<RenderWindow, std::string>;

    explicit RenderWindow(RenderWindow const&) = delete;
    auto operator=(RenderWindow const&) -> RenderWindow& = delete;

    explicit RenderWindow(RenderWindow&&) noexcept = default;
    auto operator=(RenderWindow&& rhs) noexcept -> RenderWindow&;

    ~RenderWindow() = default;

    /// Creates a render window or returns an error if creation failed.
    /// \param[in] config
    ///     The setting to configure the window with.
    /// \return
    ///     An expected of the newly created window, or an error if creation failed.
    [[nodiscard]] static auto create(Config const& config = Config{}) -> Expected;

    /// Creates a render window attached to an externally owned Win32 HWND handle.
    /// \note The caller retains ownership of the external Win32 handle.
    /// \param[in] handle
    ///     Existing Win32 HWND handle.
    /// \param[in] config
    ///     Optional configuration supplying pixel format parameters such as colour depth.
    /// \return
    ///     An expected containing the wrapped render window, or an error message if creation failed.
    [[nodiscard]] static auto attach(WindowHandle handle, Config const& config = Config{}) -> Expected;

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

    /// Query the HiDPI backing scale factor for the window.
    [[nodiscard]] auto backingScaleFactor() const noexcept -> double { return mWindow.backingScaleFactor(); }

    /// Query the drawable pixel width of the window.
    [[nodiscard]] auto drawableWidth() const noexcept -> std::uint32_t { return mWindow.drawableWidth(); }

    /// Query the drawable pixel height of the window.
    [[nodiscard]] auto drawableHeight() const noexcept -> std::uint32_t { return mWindow.drawableHeight(); }

    /// Brings the window to the front and makes it visible.
    auto show() -> void { mWindow.show(); }

    /// Synchronises stored dimensions with the underlying Win32 window.
    auto resize() -> void { mWindow.resize(); }

    /// Runs the Win32 message loop for interactive rendering.
    auto run() -> void { mWindow.run(); }

    /// Access the underlying Win32 window handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return mWindow.getHandle(); }

    /// Access the underlying WGL OpenGL context.
    [[nodiscard]] auto context() noexcept -> Context& { return mContext; }

    /// Access the underlying WGL OpenGL context (const).
    [[nodiscard]] auto context() const noexcept -> Context const& { return mContext; }

private:
    explicit RenderWindow(gfx::win32::RenderWindow&& window, Context&& context) noexcept;

    gfx::win32::RenderWindow mWindow;
    Context mContext;
};

} // namespace morpheus::gfx::gl4::wgl
