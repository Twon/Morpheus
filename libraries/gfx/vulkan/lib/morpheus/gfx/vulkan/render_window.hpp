#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/platform/os.hpp>

#include <vulkan/vulkan_raii.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace morpheus::gfx::vulkan
{

class RenderSystem;

/// \class RenderWindow
///     A specialisation of the render window for the Vulkan graphics API,
///     combining the platform OS window with an internally managed Vulkan presentation surface.
/// \par Moved-from state
///     A moved-from RenderWindow transfers ownership of both its underlying OS window and internal Vulkan
///     presentation surface, remaining in a safe empty state where member functions no-op or return neutral defaults.
class RenderWindow
{
public:
    using WindowHandle = gfx::os::RenderWindow::WindowHandle;
    using Config = gfx::os::RenderWindow::Config;
    using Expected = conf::exp::expected<RenderWindow, std::string>;

    explicit RenderWindow(RenderWindow const&) = delete;
    auto operator=(RenderWindow const&) -> RenderWindow& = delete;

    explicit RenderWindow(RenderWindow&&) noexcept = default;
    auto operator=(RenderWindow&& rhs) noexcept -> RenderWindow&;

    ~RenderWindow() = default;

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

    /// Query the HiDPI backing scale factor for the window.
    [[nodiscard]] auto backingScaleFactor() const noexcept -> double { return mWindow.backingScaleFactor(); }

    /// Query the drawable pixel width of the window.
    [[nodiscard]] auto drawableWidth() const noexcept -> std::uint32_t { return mWindow.drawableWidth(); }

    /// Query the drawable pixel height of the window.
    [[nodiscard]] auto drawableHeight() const noexcept -> std::uint32_t { return mWindow.drawableHeight(); }

    /// Brings the window to the front and makes it visible.
    auto show() -> void { mWindow.show(); }

    /// Synchronises stored dimensions and backing surface metrics with the native OS window.
    auto resize() -> void { mWindow.resize(); }

    /// Completes a close request for this window.
    /// \details
    ///     For owned windows, destroys the Vulkan presentation surface before closing the
    ///     underlying native OS window so surface teardown obeys platform lifetime ordering.
    ///     For externally attached windows, this is a no-op so both the borrowed native handle
    ///     and presentation surface remain intact.
    auto close() noexcept -> void;

    /// Access the underlying native OS window handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return mWindow.getHandle(); }

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    /// Access the underlying X11 display connection.
    [[nodiscard]] auto getDisplay() const noexcept -> gfx::x11::Display* { return mWindow.getDisplay(); }

    /// \copydoc gfx::x11::RenderWindow::onNativeWindowDestroyed()
    auto onNativeWindowDestroyed() noexcept -> void
    {
        if (mWindow.ownsHandle())
        {
            mSurface.clear();
        }
        mWindow.onNativeWindowDestroyed();
    }
#endif

private:
    friend class RenderSystem;

    [[nodiscard]] static auto create(vk::raii::Instance const& instance, Config const& config) -> Expected;
    [[nodiscard]] static auto attach(vk::raii::Instance const& instance, WindowHandle handle, Config const& config = {}) -> Expected;

    explicit RenderWindow(gfx::os::RenderWindow&& window, vk::raii::SurfaceKHR&& surface) noexcept;

    gfx::os::RenderWindow mWindow;
    vk::raii::SurfaceKHR mSurface;
};

} // namespace morpheus::gfx::vulkan
