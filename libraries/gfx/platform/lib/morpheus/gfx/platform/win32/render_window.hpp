#pragma once

#include <morpheus/core/base/prerequisites.hpp>
#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/core/functional/function_ref.hpp>
#include <morpheus/core/functional/overload.hpp>
#include <morpheus/gfx/platform/render_window.hpp>

#include <wil/resource.h>

#include <optional>
#include <string>
#include <variant>

namespace morpheus::gfx::win32
{

namespace detail
{

/// Shared Win32 window class name used by all Morpheus-owned render windows.
inline constexpr char const* kWindowClassName = "MorpheusRenderWindow";

/// Releases a shared reference to the Morpheus Win32 window class atom, unregistering it when the last owner closes.
void releaseWindowClass(ATOM classAtom) noexcept;

using SharedWindowClass = wil::unique_any<ATOM, decltype(&releaseWindowClass), releaseWindowClass, wil::details::pointer_access_all, ATOM, ATOM, 0, ATOM>;

/// Holds either an owned Win32 window handle (destroyed on teardown) or a borrowed external handle.
using MaybeOwnedHwnd = std::variant<wil::unique_hwnd, HWND>;

} // namespace detail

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
    using Expected = conf::exp::expected<RenderWindow, std::string>;
    using ResizeCallback = conf::fr::function_ref<void()>;

    explicit RenderWindow() = default;

    explicit RenderWindow(RenderWindow const&) = delete;
    RenderWindow& operator=(RenderWindow const&) = delete;

    explicit RenderWindow(RenderWindow&&) noexcept;
    RenderWindow& operator=(RenderWindow&&) noexcept;

    ~RenderWindow() noexcept;

    /// Creates a render window or returns an error if creation failed.
    /// \param[in] config
    ///     The setting to configure the window with.
    /// \return
    ///     An expected of the newly created window, or an error if creation failed.
    [[nodiscard]] static auto create(Config const& config = Config{}) -> Expected;

    /// Wraps an existing Win32 HWND handle without taking ownership.
    /// \param[in] window
    ///     Existing Win32 HWND handle.
    /// \param[in] config
    ///     Optional configuration supplying defaults such as colour depth.
    /// \return
    ///     An expected containing the wrapped render window, or an error message if the handle is invalid.
    [[nodiscard]] static auto attach(WindowHandle window, Config const& config = Config{}) -> Expected;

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

    /// Completes a close request for this window.
    /// \details
    ///     For owned windows created via create():
    ///     - When called on the thread that created the HWND, destroys the underlying Win32 HWND immediately
    ///       and clears the handle so teardown does not repeat destruction.
    ///     - When called from another thread, posts WM_CLOSE asynchronously to the creating thread and
    ///       retains the HWND (returned by getHandle()) and shared class reference until WM_CLOSE is processed.
    ///     For externally attached windows created via attach(), this is a no-op so the
    ///     caller's borrowed handle remains intact.
    void close() noexcept;

    /// Queries whether this window currently owns its underlying Win32 HWND handle.
    [[nodiscard]] auto ownsHandle() const noexcept -> bool
    {
        auto const* const owned = std::get_if<wil::unique_hwnd>(&mWindow);
        return owned != nullptr && static_cast<bool>(*owned);
    }

    /// Access the underlying OS Window handle.
    [[nodiscard]] auto getHandle() const noexcept -> WindowHandle
    {
        /// clang
        return std::visit(
            functional::Overload{[](wil::unique_hwnd const& owned) noexcept { return owned.get(); }, [](HWND const borrowed) noexcept { return borrowed; }},
            mWindow);
    }

    /// Access the initiating Win32 module instance handle.
    [[nodiscard]] auto getInstance() const noexcept -> HINSTANCE { return mHInstance.value_or(nullptr); }

    /// Registers an optional non-owning callback invoked after client dimensions change during resize().
    void setResizeCallback(std::optional<ResizeCallback> callback) noexcept { mResizeCallback = callback; }

private:
    explicit RenderWindow(Config const& config)
        : gfx::RenderWindow(config)
    {}

    /// Invoked when the native window is destroyed, clearing the window handle.
    void onNativeWindowDestroyed(HWND hWnd) noexcept;
    /// Destroys or schedules destruction of an owned HWND and updates shared class ownership.
    void destroyOwnedWindow(bool isDestructor) noexcept;
    /// If its an owned window then set the window long ptr to the render window.
    void setWindowLongPtrIfOwned() noexcept;
    /// Required friend declaration for Win32 message loop.
    friend LRESULT WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);

    // Declaration order guarantees reverse-order teardown:
    // mResizeCallback -> mWindow (DestroyWindow if owned) -> mWindowClass (UnregisterClass when last window closes) -> mHInstance.
    std::optional<HINSTANCE> mHInstance;           ///< HInstance of initiating module.
    detail::SharedWindowClass mWindowClass;        ///< Shared RAII handle unregistering the Win32 window class atom when the last window closes.
    detail::MaybeOwnedHwnd mWindow;                ///< Owned or borrowed OS window handle.
    std::optional<ResizeCallback> mResizeCallback; ///< Optional callback invoked when the client area resizes.
};

/// Extracts the platform display pointer for a window (unused on Win32).
template <typename Window>
[[nodiscard]] constexpr auto getNativeDisplay(Window const& /*window*/) noexcept -> void*
{
    return nullptr;
}

} // namespace morpheus::gfx::win32
