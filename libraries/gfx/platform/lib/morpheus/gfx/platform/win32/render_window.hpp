#pragma once

#include <morpheus/core/base/prerequisites.hpp>
#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/platform/render_window.hpp>

#include <wil/resource.h>

#include <optional>
#include <string>

namespace morpheus::gfx::win32
{

/// \class RenderWindow
///     A specialisation of the render window for the Windows platform based on the Win32 API.
/// \par Moved-from state
///     A moved-from (or default-constructed) RenderWindow releases ownership of its Win32 `HWND` (`mWindow == nullptr`).
///     All member functions guard against a null `mWindow` so that moved-from instances—and synchronous `WM_SIZE`
///     callbacks dispatched during `CreateWindow` before `mWindow` is assigned—safely no-op or return neutral defaults
///     instead of invoking Win32 APIs with a null handle.
class RenderWindow : protected gfx::RenderWindow
{
public:
    using WindowHandle = HWND;
    using Config = gfx::RenderWindow::Config;

    explicit RenderWindow() = default;

    explicit RenderWindow(RenderWindow const&) = delete;
    RenderWindow& operator=(RenderWindow const&) = delete;

    explicit RenderWindow(RenderWindow&&) noexcept;
    RenderWindow& operator=(RenderWindow&&) noexcept;

    ~RenderWindow();

    /// Creates a render window or returns an error if creation failed.
    /// \param[in] config
    ///     The setting to configure the window with.
    /// \return
    ///     An expected of the newly created window, or an error if creation failed.
    static conf::exp::expected<RenderWindow, std::string> create(Config const& config = Config{});

    /// \copydoc gfx::RenderWindow::name()
    [[nodiscard]] auto name() const noexcept -> std::string const& { return gfx::RenderWindow::name(); }

    /// \copydoc gfx::RenderTarget::width()
    [[nodiscard]] std::uint16_t width() const noexcept { return gfx::RenderWindow::width(); }

    /// \copydoc gfx::RenderTarget::height()
    [[nodiscard]] std::uint16_t height() const noexcept { return gfx::RenderWindow::height(); }

    /// \copydoc gfx::RenderTarget::colourDepth()
    [[nodiscard]] std::uint16_t colourDepth() const noexcept { return gfx::RenderWindow::colourDepth(); }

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

    /// Does the window currently have input focus?
    [[nodiscard]] bool hasFocus() const noexcept;

    /// Query the HiDPI backing scale factor for the window (defaults to 1.0).
    [[nodiscard]] auto backingScaleFactor() const noexcept -> double;

    /// Query the drawable pixel width of the window.
    [[nodiscard]] auto drawableWidth() const noexcept -> std::uint32_t;

    /// Query the drawable pixel height of the window.
    [[nodiscard]] auto drawableHeight() const noexcept -> std::uint32_t;

    //    void isHidden(bool const hidden) const noexcept
    //    void isFocus(bool const focus) const noexcept
    //    void isVisible(bool const visible) const noexcept

    void show();

    void resize();

    /// Runs the Win32 message loop for interactive rendering.
    void run();

    /// Access the underlying OS Window handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle { return mWindow.get(); }

    /// Access the initiating Win32 module instance handle.
    [[nodiscard]] auto getInstance() const noexcept -> HINSTANCE { return mHInstance.value_or(nullptr); }

private:
    explicit RenderWindow(Config const& config)
        : gfx::RenderWindow(config)
    {}

    friend LRESULT WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

    std::optional<HINSTANCE> mHInstance; /// HInstance of initiating module.
    wil::unique_hwnd mWindow;            /// OS window handle.
};

} // namespace morpheus::gfx::win32
