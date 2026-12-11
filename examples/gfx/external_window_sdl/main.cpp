/// \file main.cpp
/// \brief Cross-platform example demonstrating how to attach a Morpheus RenderWindow
///        (and graphics API render system) to an externally owned SDL3 window.
///
/// The SDL3 application owns the native host window, while Morpheus wraps the native
/// handle non-owningly:
///   - Windows: HWND from SDL_PROP_WINDOW_WIN32_HWND_POINTER
///   - macOS:   NSWindow* from SDL_PROP_WINDOW_COCOA_WINDOW_POINTER
///   - Linux:   X11 Window (XID) from SDL_PROP_WINDOW_X11_WINDOW_NUMBER
///
/// Press 'D' to detach and re-attach the Morpheus window at runtime without destroying
/// the host SDL3 window, or 'Esc' to exit.

#include <morpheus/application/po/options.hpp>
#include <morpheus/core/base/platform.hpp>
#include <morpheus/core/conformance/format.hpp>
#include <morpheus/core/conformance/print.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/os.hpp>
#include <morpheus/vis/render_system_factory.hpp>

#include <boost/hana.hpp>

#include <SDL3/SDL.h>

#include <concepts>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
extern "C" {
struct _XDisplay;
auto XSync(_XDisplay* display, int discard) -> int;
}
#endif

// LCOV_EXCL_START
namespace
{

struct ExampleOptions
{
    bool smokeTest = false;

    void addOptions(boost::program_options::options_description& options)
    {
        options.add_options()(
            "smoke-test", boost::program_options::bool_switch(&smokeTest), "Attach Morpheus to the SDL3 window, print status, and exit immediately.");
    }
};

[[nodiscard]] auto extractNativeHandle(SDL_Window* const window) -> morpheus::gfx::os::RenderWindow::WindowHandle
{
    if (window == nullptr)
    {
        return {};
    }

    SDL_PropertiesID const props = SDL_GetWindowProperties(window);
    if (props == 0)
    {
        return {};
    }

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
    return static_cast<morpheus::gfx::os::RenderWindow::WindowHandle>(
        SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
    return static_cast<morpheus::gfx::os::RenderWindow::WindowHandle>(
        SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr));
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    if (auto* const x11Display = static_cast<_XDisplay*>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
        x11Display != nullptr)
    {
        ::XSync(x11Display, 0);
    }
    return static_cast<morpheus::gfx::os::RenderWindow::WindowHandle>(
        SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
#else
    return {};
#endif
}

template <typename RS>
concept SupportsExternalWindow =
    morpheus::gfx::concepts::RenderSystem<RS> && std::same_as<typename RS::Window::WindowHandle, morpheus::gfx::os::RenderWindow::WindowHandle>;

template <typename RS>
struct OwnedSystemWindow
{
    OwnedSystemWindow(std::optional<RS>&& rs, typename RS::Window&& win) noexcept
        : system(std::move(rs))
        , window(std::move(win))
    {}

    // Stored before window so the window/surface is destroyed before the render system.
    std::optional<RS> system;
    typename RS::Window window;

    [[nodiscard]] static constexpr auto backendName() noexcept -> std::string_view { return RS::getGraphicsApi(); }
};

struct PlatformOsWindow
{
    explicit PlatformOsWindow(morpheus::gfx::os::RenderWindow&& win) noexcept
        : window(std::move(win))
    {}

    morpheus::gfx::os::RenderWindow window;

    [[nodiscard]] static constexpr auto backendName() noexcept -> std::string_view { return "Platform OS Window"; }
};

struct BackendVariantTraits
{
    static constexpr auto variantType = []() consteval
    {
        namespace hana = boost::hana;
        constexpr auto supportedSystems = hana::filter(hana::to_tuple(hana::values(morpheus::vis::RenderSystemFactory::availableAPIs())),
                                                       [](auto rsType) { return hana::bool_c<SupportsExternalWindow<typename decltype(rsType)::type>>; });
        constexpr auto entryTypes =
            hana::transform(supportedSystems, [](auto rsType) { return hana::type_c<OwnedSystemWindow<typename decltype(rsType)::type>>; });
        constexpr auto allTypes = hana::concat(hana::make_tuple(hana::type_c<std::monostate>, hana::type_c<PlatformOsWindow>), entryTypes);
        return hana::unpack(allTypes, hana::template_<std::variant>);
    }();

    using Type = typename decltype(+variantType)::type;
};

class AttachedBackend
{
public:
    using BackendVariant = BackendVariantTraits::Type;

    [[nodiscard]] auto isAttached() const noexcept -> bool { return !std::holds_alternative<std::monostate>(mBackend); }

    [[nodiscard]] auto attach(morpheus::gfx::os::RenderWindow::WindowHandle const handle,
                              morpheus::gfx::WindowConfig const& config,
                              morpheus::vis::API const preferredApi) -> morpheus::conf::exp::expected<void, std::string>
    {
        detach();

        bool attached = false;
        auto const tryPass = [&](bool const matchPreferredOnly)
        {
            boost::hana::for_each(morpheus::vis::RenderSystemFactory::availableAPIs(),
                                  [&](auto const& pair)
                                  {
                                      if (attached)
                                      {
                                          return;
                                      }
                                      using ApiConstant = typename decltype(+boost::hana::first(pair))::type;
                                      constexpr auto api = ApiConstant::value;
                                      if (matchPreferredOnly != (api == preferredApi))
                                      {
                                          return;
                                      }
                                      using RS = typename decltype(+boost::hana::second(pair))::type;
                                      if constexpr (SupportsExternalWindow<RS>)
                                      {
                                          attached = tryAttachRenderSystem<RS>(handle, config);
                                      }
                                  });
        };

        // Try the requested API first, then fall back across remaining compiled render systems.
        tryPass(true);
        if (!attached)
        {
            tryPass(false);
        }

        if (attached)
        {
            return {};
        }

        auto osWindow = morpheus::gfx::os::RenderWindow::attach(handle, config);
        if (!osWindow)
        {
            return morpheus::conf::exp::unexpected(std::move(osWindow).error());
        }

        mBackend.emplace<PlatformOsWindow>(std::move(osWindow).value());
        return {};
    }

    void resize()
    {
        std::visit(
            [](auto& entry)
            {
                if constexpr (!std::is_same_v<std::decay_t<decltype(entry)>, std::monostate>)
                {
                    entry.window.resize();
                }
            },
            mBackend);
    }

    [[nodiscard]] auto describeStatus() const -> std::string
    {
        return std::visit(
            [](auto const& entry) -> std::string
            {
                using Entry = std::decay_t<decltype(entry)>;
                if constexpr (std::is_same_v<Entry, std::monostate>)
                {
                    return "Detached (SDL3 window remains alive)";
                }
                else
                {
                    auto const& w = entry.window;
                    return morpheus::conf::fmt::format("Attached ({}) | Logical: {}x{} | Drawable: {}x{} | Scale: {:.2f}x",
                                                       Entry::backendName(),
                                                       w.width(),
                                                       w.height(),
                                                       w.drawableWidth(),
                                                       w.drawableHeight(),
                                                       w.backingScaleFactor());
                }
            },
            mBackend);
    }

    void detach() { mBackend.emplace<std::monostate>(); }

private:
    template <SupportsExternalWindow RS>
    [[nodiscard]] auto tryAttachRenderSystem(morpheus::gfx::os::RenderWindow::WindowHandle const handle, morpheus::gfx::WindowConfig const& config) -> bool
    {
        if constexpr (std::default_initializable<RS> && requires(RS const& rs) { rs.attachWindow(handle, config); })
        {
            RS system{};
            if (auto window = system.attachWindow(handle, config); window)
            {
                mBackend.template emplace<OwnedSystemWindow<RS>>(std::optional<RS>(std::move(system)), std::move(window).value());
                return true;
            }
        }
        else if constexpr (requires(RS const& rs) {
                               RS::create();
                               rs.attachWindow(handle, config);
                           })
        {
            if (auto system = RS::create(); system)
            {
                if (auto window = system->attachWindow(handle, config); window)
                {
                    mBackend.template emplace<OwnedSystemWindow<RS>>(std::optional<RS>(std::move(system).value()), std::move(window).value());
                    return true;
                }
            }
        }
        else if constexpr (requires(RS const& rs) {
                               RS::enumerateAdapters();
                               RS::create(RS::enumerateAdapters().front());
                               rs.attachWindow(handle, config);
                           })
        {
            if (auto const adapters = RS::enumerateAdapters(); !adapters.empty())
            {
                if (auto system = RS::create(adapters.front()); system)
                {
                    if (auto window = system->attachWindow(handle, config); window)
                    {
                        mBackend.template emplace<OwnedSystemWindow<RS>>(std::optional<RS>(std::move(system).value()), std::move(window).value());
                        return true;
                    }
                }
            }
        }
        else if constexpr (requires { RS::Window::attach(handle, config); })
        {
            if (auto window = RS::Window::attach(handle, config); window)
            {
                mBackend.template emplace<OwnedSystemWindow<RS>>(std::optional<RS>{}, std::move(window).value());
                return true;
            }
        }
        return false;
    }

    BackendVariant mBackend;
};

void syncX11DisplayIfLinux(SDL_Window* const window)
{
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    if (window == nullptr)
    {
        return;
    }
    if (SDL_PropertiesID const props = SDL_GetWindowProperties(window); props != 0)
    {
        if (auto* const x11Display = static_cast<_XDisplay*>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
            x11Display != nullptr)
        {
            ::XSync(x11Display, 0);
        }
    }
#else
    (void)window;
#endif
}

} // namespace

int main(int argc, char* argv[])
{
    morpheus::gfx::WindowConfig windowConfig;
    morpheus::vis::RenderSystemFactory renderSystemFactory;
    ExampleOptions exampleOptions;

    if (auto const result =
            morpheus::application::po::parseProgramOptions(argc,
                                                           argv,
                                                           morpheus::application::po::HelpDocumentation{
                                                               "ExternalWindowSDL",
                                                               "Demonstrates embedding a Morpheus RenderWindow in an externally owned SDL3 window.",
                                                               std::nullopt,
                                                           },
                                                           windowConfig,
                                                           renderSystemFactory,
                                                           exampleOptions))
    {
        return result.value();
    }

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11");
#endif

    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        morpheus::conf::print::print("Failed to initialise SDL3 video subsystem: {}\n", SDL_GetError());
        return 1;
    }

    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
    if (exampleOptions.smokeTest || !windowConfig.visible)
    {
        flags |= SDL_WINDOW_HIDDEN;
    }
    else if (windowConfig.fullScreen)
    {
        flags |= SDL_WINDOW_FULLSCREEN;
    }

    SDL_Window* const sdlWindow = SDL_CreateWindow(windowConfig.windowName.c_str(), windowConfig.width, windowConfig.height, flags);
    if (sdlWindow == nullptr)
    {
        morpheus::conf::print::print("Failed to create SDL3 window: {}\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    AttachedBackend backend;
    auto const attachMorpheus = [&]() -> bool
    {
        auto const handle = extractNativeHandle(sdlWindow);
        if (handle == morpheus::gfx::os::RenderWindow::WindowHandle{})
        {
            morpheus::conf::print::print("Failed to extract native OS handle from SDL3 window\n");
            return false;
        }
        if (auto result = backend.attach(handle, windowConfig, renderSystemFactory.getActiveAPI()); !result)
        {
            morpheus::conf::print::print("Failed to attach Morpheus window: {}\n", result.error());
            return false;
        }
        return true;
    };

    auto const updateWindowTitle = [&]()
    {
        auto const title = morpheus::conf::fmt::format("{} — {} | [D] Toggle Attach/Detach, [Esc] Quit", windowConfig.windowName, backend.describeStatus());
        SDL_SetWindowTitle(sdlWindow, title.c_str());
    };

    bool const attached = attachMorpheus();
    updateWindowTitle();

    if (exampleOptions.smokeTest)
    {
        morpheus::conf::print::print("ExternalWindowSDL smoke test: {}\n", backend.describeStatus());
        // Always release the non-owning Morpheus wrapper before SDL destroys the host window.
        backend.detach();
        SDL_DestroyWindow(sdlWindow);
        SDL_Quit();
        return attached ? 0 : 1;
    }

    bool running = true;
    SDL_Event event{};
    while (running && SDL_WaitEvent(&event))
    {
        switch (event.type)
        {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            running = false;
            break;
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            if (backend.isAttached())
            {
                syncX11DisplayIfLinux(sdlWindow);
                backend.resize();
                updateWindowTitle();
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            if (event.key.key == SDLK_ESCAPE)
            {
                running = false;
            }
            else if (event.key.key == SDLK_D)
            {
                if (backend.isAttached())
                {
                    backend.detach();
                }
                else
                {
                    (void)attachMorpheus();
                }
                updateWindowTitle();
            }
            break;
        default:
            break;
        }
    }

    // Always release the non-owning Morpheus wrapper before SDL destroys the host window.
    backend.detach();
    SDL_DestroyWindow(sdlWindow);
    SDL_Quit();
    return 0;
}
// LCOV_EXCL_STOP
