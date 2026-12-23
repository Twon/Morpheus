#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/core/conformance/value_types.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/render_window.hpp>
#include <morpheus/gfx/platform/window_loop.hpp>
#include <morpheus/vis/render_system_factory.hpp>
#include <morpheus/vis/tui.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace morpheus::vis
{

/*! \class Visualisation
        The visualisation component acts as a facade encapsulating all rendering activities of an application,
        hiding the underlying render system and window internals from callers while supporting one or more windows.
    \tparam R
        The render system used internally by the visualisation.
 */
template <gfx::concepts::RenderSystem R>
class Visualisation
{
public:
    using Config = VisualisationConfig;                    ///< The configuration options for visualisation setup.
    using WindowHandle = typename R::Window::WindowHandle; ///< Native OS window handle type for the render system.
    using UpdateCallback = gfx::WindowLoop::UpdateCallback;

    explicit Visualisation(Visualisation const&) = delete;
    Visualisation& operator=(Visualisation const&) = delete;

    explicit Visualisation(Visualisation&&) noexcept = default;
    Visualisation& operator=(Visualisation&&) noexcept = default;

    /// Create a visualisation instance encapsulating the given render system and a window built from configuration.
    /// \param[in] renderSystem
    ///     The render system to own.
    /// \param[in] config
    ///     The configuration parameters for creating the internal render window.
    /// \return An expected containing the created Visualisation or an error message.
    [[nodiscard]] static auto create(R&& renderSystem, gfx::WindowConfig const& config = {}) -> conf::exp::expected<Visualisation, std::string>;

    /// Create a visualisation instance by instantiating the render system via `R::create()` and creating its window.
    /// \param[in] config
    ///     The configuration parameters for creating the internal render window.
    /// \return An expected containing the created Visualisation or an error message.
    [[nodiscard]] static auto create(gfx::WindowConfig const& config = {}) -> conf::exp::expected<Visualisation, std::string>
    requires requires { R::create(); };

    /// Create a visualisation instance encapsulating the given render system and zero or more windows built from configurations.
    /// \param[in] renderSystem
    ///     The render system to own.
    /// \param[in] configs
    ///     The configuration parameters for each internal render window to create.
    /// \return An expected containing the created Visualisation or an error message.
    [[nodiscard]] static auto createWindows(R&& renderSystem, std::span<gfx::WindowConfig const> configs) -> conf::exp::expected<Visualisation, std::string>;

    /// Create a visualisation instance by instantiating the render system via `R::create()` and creating zero or more windows.
    /// \param[in] configs
    ///     The configuration parameters for each internal render window to create.
    /// \return An expected containing the created Visualisation or an error message.
    [[nodiscard]] static auto createWindows(std::span<gfx::WindowConfig const> configs) -> conf::exp::expected<Visualisation, std::string>
    requires requires { R::create(); };

    /// Attach a visualisation instance encapsulating the given render system to an externally owned native window handle.
    /// \note The caller retains ownership of the external OS window handle.
    /// \param[in] renderSystem
    ///     The render system to own.
    /// \param[in] externalWindowHandle
    ///     Existing native OS window handle (HWND on Windows, NSWindow*/NSView* on macOS, X11 Window on Linux).
    /// \param[in] config
    ///     Optional configuration parameters supplying defaults such as colour depth.
    /// \return An expected containing the attached Visualisation or an error message.
    [[nodiscard]] static auto attach(R&& renderSystem, WindowHandle externalWindowHandle, gfx::WindowConfig const& config = {})
        -> conf::exp::expected<Visualisation, std::string>;

    /// Create and add a new window to the visualisation.
    /// \param[in] config
    ///     The configuration parameters for the new render window.
    /// \param[in] onUpdate
    ///     Optional per-iteration update callback invoked by WindowLoop while the window remains open.
    /// \return An expected containing the index of the newly added window, or an error message.
    [[nodiscard]] auto addWindow(gfx::WindowConfig const& config = {}, UpdateCallback onUpdate = {}) -> conf::exp::expected<std::size_t, std::string>;

    /// Attach an externally owned native window handle to the visualisation.
    /// \note The caller retains ownership of the external OS window handle.
    /// \param[in] externalWindowHandle
    ///     Existing native OS window handle.
    /// \param[in] config
    ///     Optional configuration parameters supplying defaults such as colour depth.
    /// \param[in] onUpdate
    ///     Optional per-iteration update callback invoked by WindowLoop while the window remains open.
    /// \return An expected containing the index of the newly attached window, or an error message.
    [[nodiscard]] auto attachWindow(WindowHandle externalWindowHandle, gfx::WindowConfig const& config = {}, UpdateCallback onUpdate = {})
        -> conf::exp::expected<std::size_t, std::string>;

    /// Assign or replace the per-iteration update callback for the window at \p index.
    /// \note Must be called while run() is not executing; dynamic callback updates during run() are not yet supported.
    /// \param[in] index
    ///     Zero-based window index.
    /// \param[in] onUpdate
    ///     Callback to invoke on each loop iteration.
    /// \return `true` if \p index is valid and run() is not active; `false` otherwise.
    auto setWindowUpdateCallback(std::size_t index, UpdateCallback onUpdate) -> bool;

    /// Query the number of windows managed by this visualisation.
    [[nodiscard]] auto windowCount() const noexcept -> std::size_t { return mWindows.size(); }

    /// Register program options for command-line parsing.
    /// \param[in,out] options
    ///     The boost options description to register with.
    auto addOptions(boost::program_options::options_description& /*options*/) -> void {}

    /// Run the visualisation's event loop across all managed windows.
    auto run() -> void;

private:
    using RenderSystemType = R;
    using WindowType = typename R::Window;

    struct WindowEntry
    {
        explicit WindowEntry(WindowType&& win, UpdateCallback cb = {}) noexcept
            : window(std::move(win))
            , onUpdate(std::move(cb))
        {}

        WindowType window;
        UpdateCallback onUpdate;
    };

    /// Pointer-stable storage for managed window entries.
    /// \note Each entry is wrapped in `conf::vt::indirect` so that `WindowType` object addresses remain
    ///       stable across vector reallocations (e.g. when adding windows while `WindowLoop` holds
    ///       references to registered windows in resize callbacks) and across moves of `Visualisation`.
    using WindowEntryStorage = std::vector<conf::vt::indirect<WindowEntry>>;

    explicit Visualisation(RenderSystemType&& renderSystem, WindowEntryStorage&& windows);

    RenderSystemType mRenderSystem;
    WindowEntryStorage mWindows;
    gfx::WindowLoop mWindowLoop;
};

template <gfx::concepts::RenderSystem R>
Visualisation<R>::Visualisation(RenderSystemType&& renderSystem, WindowEntryStorage&& windows)
    : mRenderSystem(std::move(renderSystem))
    , mWindows(std::move(windows))
{
    for (auto& entry : mWindows)
    {
        (void)mWindowLoop.addWindow(entry->window, entry->onUpdate);
    }
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::create(R&& renderSystem, gfx::WindowConfig const& config) -> conf::exp::expected<Visualisation<R>, std::string>
{
    std::array<gfx::WindowConfig, 1> const configs{config};
    return createWindows(std::move(renderSystem), configs);
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::create(gfx::WindowConfig const& config) -> conf::exp::expected<Visualisation<R>, std::string>
requires requires { R::create(); }
{
    std::array<gfx::WindowConfig, 1> const configs{config};
    return createWindows(configs);
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::createWindows(R&& renderSystem, std::span<gfx::WindowConfig const> const configs) -> conf::exp::expected<Visualisation<R>, std::string>
{
    WindowEntryStorage windows;
    windows.reserve(configs.size());
    for (auto const& config : configs)
    {
        auto window = renderSystem.createWindow(config);
        if (!window)
        {
            return conf::exp::unexpected(std::move(window).error());
        }
        windows.emplace_back(std::in_place, std::move(window).value());
    }
    return conf::exp::expected<Visualisation<R>, std::string>(Visualisation<R>(std::move(renderSystem), std::move(windows)));
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::createWindows(std::span<gfx::WindowConfig const> const configs) -> conf::exp::expected<Visualisation<R>, std::string>
requires requires { R::create(); }
{
    auto renderSystem = R::create();
    if (!renderSystem)
    {
        return conf::exp::unexpected(std::move(renderSystem).error());
    }
    return createWindows(std::move(renderSystem).value(), configs);
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::attach(R&& renderSystem, WindowHandle const externalWindowHandle, gfx::WindowConfig const& config)
    -> conf::exp::expected<Visualisation<R>, std::string>
{
    auto window = renderSystem.attachWindow(externalWindowHandle, config);
    if (!window)
    {
        return conf::exp::unexpected(std::move(window).error());
    }
    WindowEntryStorage windows;
    windows.emplace_back(std::in_place, std::move(window).value());
    return conf::exp::expected<Visualisation<R>, std::string>(Visualisation<R>(std::move(renderSystem), std::move(windows)));
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::addWindow(gfx::WindowConfig const& config, UpdateCallback onUpdate) -> conf::exp::expected<std::size_t, std::string>
{
    auto window = mRenderSystem.createWindow(config);
    if (!window)
    {
        return conf::exp::unexpected(std::move(window).error());
    }
    mWindows.emplace_back(std::in_place, std::move(window).value(), std::move(onUpdate));
    auto& entry = *mWindows.back();
    (void)mWindowLoop.addWindow(entry.window, entry.onUpdate);
    return mWindows.size() - 1u;
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::attachWindow(WindowHandle const externalWindowHandle, gfx::WindowConfig const& config, UpdateCallback onUpdate)
    -> conf::exp::expected<std::size_t, std::string>
{
    auto window = mRenderSystem.attachWindow(externalWindowHandle, config);
    if (!window)
    {
        return conf::exp::unexpected(std::move(window).error());
    }
    mWindows.emplace_back(std::in_place, std::move(window).value(), std::move(onUpdate));
    auto& entry = *mWindows.back();
    (void)mWindowLoop.addWindow(entry.window, entry.onUpdate);
    return mWindows.size() - 1u;
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::setWindowUpdateCallback(std::size_t const index, UpdateCallback onUpdate) -> bool
{
    if (index >= mWindows.size() || mWindowLoop.isRunning())
    {
        return false;
    }
    auto& entry = *mWindows[index];
    entry.onUpdate = std::move(onUpdate);
    if (mWindowLoop.removeWindow(entry.window))
    {
        (void)mWindowLoop.addWindow(entry.window, entry.onUpdate);
    }
    return true;
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::run() -> void
{
    if (mWindowLoop.isRunning())
    {
        return;
    }
    mWindowLoop.run();
}

} // namespace morpheus::vis
