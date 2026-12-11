#pragma once

#include <morpheus/core/conformance/expected.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/render_window.hpp>
#include <morpheus/vis/render_system_factory.hpp>
#include <morpheus/vis/tui.hpp>

#include <concepts>
#include <string>
#include <utility>

namespace morpheus::vis
{

/*! \class Visualisation
        The visualisation component acts as a facade encapsulating all rendering activities of an application,
        hiding the underlying render system and window internals from callers.
    \tparam R
        The render system used internally by the visualisation.
 */
template <gfx::concepts::RenderSystem R>
class Visualisation
{
public:
    using Config = VisualisationConfig;                    ///< The configuration options for visualisation setup.
    using WindowHandle = typename R::Window::WindowHandle; ///< Native OS window handle type for the render system.

    explicit Visualisation(Visualisation const&) = delete;
    Visualisation& operator=(Visualisation const&) = delete;

    explicit Visualisation(Visualisation&&) = default;
    Visualisation& operator=(Visualisation&&) = default;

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

    /// Create a visualisation instance encapsulating the given render system and wrapping an externally owned native window handle.
    /// \note The caller retains ownership of the external OS window handle.
    /// \param[in] renderSystem
    ///     The render system to own.
    /// \param[in] externalWindowHandle
    ///     Existing native OS window handle (HWND on Windows, NSWindow*/NSView* on macOS, X11 Window on Linux).
    /// \param[in] config
    ///     Optional configuration parameters supplying defaults such as colour depth.
    /// \return An expected containing the created Visualisation or an error message.
    template <std::same_as<typename R::Window::WindowHandle> Handle>
    [[nodiscard]] static auto create(R&& renderSystem, Handle externalWindowHandle, gfx::WindowConfig const& config = {})
        -> conf::exp::expected<Visualisation, std::string>;

    /// Register program options for command-line parsing.
    /// \param[in,out] options
    ///     The boost options description to register with.
    auto addOptions(boost::program_options::options_description& /*options*/) -> void {}

    /// Run the visualisation's event loop.
    auto run() -> void;

private:
    using RenderSystemType = R;
    using WindowType = typename R::Window;

    explicit Visualisation(RenderSystemType&& renderSystem, WindowType&& window);

    RenderSystemType mRenderSystem;
    WindowType mWindow;
};

template <gfx::concepts::RenderSystem R>
Visualisation<R>::Visualisation(RenderSystemType&& renderSystem, WindowType&& window)
    : mRenderSystem(std::move(renderSystem))
    , mWindow(std::move(window))
{}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::create(R&& renderSystem, gfx::WindowConfig const& config) -> conf::exp::expected<Visualisation<R>, std::string>
{
    auto window = renderSystem.createWindow(config);
    if (!window)
    {
        return conf::exp::unexpected(std::move(window).error());
    }
    return conf::exp::expected<Visualisation<R>, std::string>(Visualisation<R>(std::move(renderSystem), std::move(window).value()));
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::create(gfx::WindowConfig const& config) -> conf::exp::expected<Visualisation<R>, std::string>
requires requires { R::create(); }
{
    auto renderSystem = R::create();
    if (!renderSystem)
    {
        return conf::exp::unexpected(std::move(renderSystem).error());
    }
    return create(std::move(renderSystem).value(), config);
}

template <gfx::concepts::RenderSystem R>
template <std::same_as<typename R::Window::WindowHandle> Handle>
auto Visualisation<R>::create(R&& renderSystem, Handle const externalWindowHandle, gfx::WindowConfig const& config)
    -> conf::exp::expected<Visualisation<R>, std::string>
{
    auto window = renderSystem.createWindow(externalWindowHandle, config);
    if (!window)
    {
        return conf::exp::unexpected(std::move(window).error());
    }
    return conf::exp::expected<Visualisation<R>, std::string>(Visualisation<R>(std::move(renderSystem), std::move(window).value()));
}

template <gfx::concepts::RenderSystem R>
auto Visualisation<R>::run() -> void
{
    mWindow.run();
}

} // namespace morpheus::vis
