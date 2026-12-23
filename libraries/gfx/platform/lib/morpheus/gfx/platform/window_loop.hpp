#pragma once

#include <morpheus/core/conformance/value_types.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>
#include <morpheus/gfx/platform/os.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace morpheus::gfx
{

/// \class WindowLoop
///     Cross-platform event loop managing OS message pumping, resize notifications,
///     and per-frame update callbacks across one or more RenderWindow instances.
/// \par Re-entrancy
///     Update and resize callbacks may re-entrantly mutate the loop on the same thread
///     (for example via removeWindow(), addWindow(), clear(), or stop()) without
///     invalidating the active callback or skipping subsequent windows in the same pass.
///     Callbacks are held with shared ownership during dispatch so that self-removal
///     preserves both callable lifetime and mutable by-value state across iterations:
///     \code
///     morpheus::gfx::WindowLoop loop;
///     loop.addWindow(window, [&loop, &window, frames = 0]() mutable {
///         if (++frames >= 3)
///         {
///             loop.removeWindow(window); // Safe: callback remains valid until return.
///         }
///     });
///     loop.run();
///     \endcode
/// \par Threading
///     addWindow(), removeWindow(), clear(), windowCount(), pollEvents(), and run() must
///     be called from the event-loop thread (the main thread on macOS). Only stop() and
///     isRunning() may be called concurrently from another thread.
class WindowLoop
{
public:
    using UpdateCallback = std::function<void()>;
    using ResizeCallback = std::function<void()>;
    using CloseCallback = std::function<void()>;

    WindowLoop();
    ~WindowLoop();

    WindowLoop(WindowLoop const&) = delete;
    auto operator=(WindowLoop const&) -> WindowLoop& = delete;

    WindowLoop(WindowLoop&&) noexcept;
    auto operator=(WindowLoop&&) noexcept -> WindowLoop&;

    /// Registers a RenderWindow with the loop along with an optional per-iteration update callback.
    /// \note The caller must ensure \p window remains valid (not moved or destroyed) while registered,
    ///       or call removeWindow() before moving/destroying it.
    /// \param[in] window
    ///     The render window to track. Windows with a null/invalid native handle are ignored.
    /// \param[in] onUpdate
    ///     Optional callback invoked on each loop iteration while the window remains open.
    /// \return `true` if the window was registered; `false` if its handle is invalid or already registered.
    template <concepts::RenderWindow Window>
    auto addWindow(Window& window, UpdateCallback onUpdate = {}) -> bool
    {
        auto const nativeHandle = toNativeHandle(window.getHandle());
        if (nativeHandle == 0u)
        {
            return false;
        }

        ResizeCallback onResize = [&window]() { window.resize(); };
        CloseCallback onClose;
        if constexpr (requires { window.close(); })
        {
            onClose = [&window]() { window.close(); };
        }
        CloseCallback onDestroy;
        if constexpr (requires { window.onNativeWindowDestroyed(); })
        {
            onDestroy = [&window]() { window.onNativeWindowDestroyed(); };
        }
        return addWindowImpl(nativeHandle,
                             os::getNativeDisplay(window),
                             std::addressof(window),
                             std::move(onResize),
                             std::move(onClose),
                             std::move(onDestroy),
                             std::move(onUpdate));
    }

    /// Unregisters a previously added RenderWindow from the loop.
    /// \param[in] window
    ///     The render window to unregister.
    /// \return `true` if the window was found and removed; `false` otherwise.
    template <concepts::RenderWindow Window>
    auto removeWindow(Window const& window) noexcept -> bool
    {
        return removeWindowImpl(toNativeHandle(window.getHandle()), os::getNativeDisplay(window), std::addressof(window));
    }

    /// Removes all registered windows from the loop.
    void clear() noexcept;

    /// Queries the number of windows currently tracked by the loop.
    [[nodiscard]] auto windowCount() const noexcept -> std::size_t;

    /// Queries whether the loop has no registered windows.
    [[nodiscard]] auto empty() const noexcept -> bool { return windowCount() == 0u; }

    /// Processes all currently pending OS events for registered windows, prunes closed windows,
    /// and invokes update callbacks for remaining windows without blocking indefinitely.
    /// \return `true` if at least one tracked window remains open and stop() has not been called.
    auto pollEvents() -> bool;

    /// Runs the event loop until all registered windows are closed or stop() is called.
    void run();

    /// Requests the running event loop to exit.
    /// \note Thread-safe: may be called from a callback or concurrently from another thread
    ///       (e.g. a timer or worker thread) to wake a blocking run() loop and exit cleanly.
    void stop() noexcept;

    /// Queries whether the loop is currently executing run().
    [[nodiscard]] auto isRunning() const noexcept -> bool;

private:
    struct Impl;

    template <typename Handle>
    [[nodiscard]] static auto toNativeHandle(Handle const handle) noexcept -> std::uintptr_t
    {
        if constexpr (std::is_pointer_v<Handle>)
        {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
            return reinterpret_cast<std::uintptr_t>(handle);
        }
        else
        {
            return static_cast<std::uintptr_t>(handle);
        }
    }

    auto addWindowImpl(std::uintptr_t nativeHandle,
                       void* nativeDisplay,
                       void const* windowId,
                       ResizeCallback onResize,
                       CloseCallback onClose,
                       CloseCallback onDestroy,
                       UpdateCallback onUpdate) -> bool;
    auto removeWindowImpl(std::uintptr_t nativeHandle, void* nativeDisplay, void const* windowId) noexcept -> bool;

    conf::vt::indirect<Impl> mImpl;
};

} // namespace morpheus::gfx
