#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>
#include <morpheus/gfx/platform/os.hpp>
#include <morpheus/vis/visualisation.hpp>

#include <boost/hana.hpp>

#include <catch2/catch_all.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <SDL3/SDL.h>

#include <concepts>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
extern "C" {
struct _XDisplay;
auto XSync(_XDisplay* display, int discard) -> int;
}
#endif

namespace morpheus::vis::test
{

namespace
{

class SdlTestRuntime
{
public:
    static auto ensureInitialized() -> bool { return instance().initialize(); }

    static void shutdown() noexcept { instance().cleanup(); }

private:
    static auto instance() -> SdlTestRuntime&
    {
        static SdlTestRuntime runtime;
        return runtime;
    }

    auto initialize() -> bool
    {
        if (mInitialized)
        {
            return true;
        }
        if (mAttempted)
        {
            return false; // LCOV_EXCL_LINE
        }
        mAttempted = true;

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        if (std::getenv("DISPLAY") == nullptr)
        {
            return false; // LCOV_EXCL_LINE
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11");
#endif

        if (!SDL_Init(SDL_INIT_VIDEO))
        {
            return false; // LCOV_EXCL_LINE
        }
        mInitialized = true;
        return true;
    }

    void cleanup() noexcept
    {
        if (!mInitialized)
        {
            return; // LCOV_EXCL_LINE
        }
        SDL_Quit();
        mInitialized = false;
    }

    bool mAttempted = false;
    bool mInitialized = false;
};

class SdlTestSessionListener final : public Catch::EventListenerBase
{
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testRunEnded(Catch::TestRunStats const& /*stats*/) override { SdlTestRuntime::shutdown(); }
};

CATCH_REGISTER_LISTENER(SdlTestSessionListener)

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
[[nodiscard]] auto extractNativeHandle(SDL_Window* const window, _XDisplay** const outDisplay = nullptr) -> gfx::os::RenderWindow::WindowHandle
{
    if (window == nullptr)
    {
        return {}; // LCOV_EXCL_LINE
    }
    SDL_PropertiesID const props = SDL_GetWindowProperties(window);
    if (props == 0)
    {
        return {}; // LCOV_EXCL_LINE
    }
    if (auto* const dpy = static_cast<_XDisplay*>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr)); dpy != nullptr)
    {
        if (outDisplay != nullptr)
        {
            *outDisplay = dpy;
        }
        ::XSync(dpy, 0);
    }
    return static_cast<gfx::os::RenderWindow::WindowHandle>(SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
}
#else
[[nodiscard]] auto extractNativeHandle(SDL_Window* const window) -> gfx::os::RenderWindow::WindowHandle
{
    if (window == nullptr)
    {
        return {}; // LCOV_EXCL_LINE
    }
    SDL_PropertiesID const props = SDL_GetWindowProperties(window);
    if (props == 0)
    {
        return {}; // LCOV_EXCL_LINE
    }
    #if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
    return static_cast<gfx::os::RenderWindow::WindowHandle>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    #elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
    return static_cast<gfx::os::RenderWindow::WindowHandle>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr));
    #else
    return {};
    #endif
}
#endif

struct SdlHostWindow
{
    SDL_Window* window = nullptr;
    gfx::os::RenderWindow::WindowHandle nativeHandle{};
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    _XDisplay* x11Display = nullptr;
#endif

    SdlHostWindow(std::string const& title, int const width, int const height)
    {
        window = SDL_CreateWindow(title.c_str(), width, height, SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);
        if (window != nullptr)
        {
            SDL_SyncWindow(window);
            SDL_PumpEvents();
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
            nativeHandle = extractNativeHandle(window, &x11Display);
#else
            nativeHandle = extractNativeHandle(window);
#endif
        }
    }

    SdlHostWindow(SdlHostWindow const&) = delete;
    auto operator=(SdlHostWindow const&) -> SdlHostWindow& = delete;

    ~SdlHostWindow() { destroy(); }

    void resizeClient(int const width, int const height)
    {
        if (window == nullptr)
        {
            return; // LCOV_EXCL_LINE
        }
        SDL_SetWindowSize(window, width, height);
        SDL_SyncWindow(window);
        SDL_PumpEvents();
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        if (x11Display != nullptr)
        {
            ::XSync(x11Display, 0);
        }
#endif
    }

    [[nodiscard]] auto clientSize() const -> std::pair<int, int>
    {
        int width = 0;
        int height = 0;
        if (window != nullptr)
        {
            SDL_GetWindowSize(window, &width, &height);
        }
        return {width, height};
    }

    [[nodiscard]] auto isNativeHandleAlive() const -> bool
    {
        if (window == nullptr || nativeHandle == gfx::os::RenderWindow::WindowHandle{})
        {
            return false;
        }
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
        return ::IsWindow(nativeHandle) != 0 && extractNativeHandle(window) == nativeHandle;
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
        return extractNativeHandle(window) == nativeHandle;
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        if (x11Display != nullptr)
        {
            ::XSync(x11Display, 0);
        }
        auto check = gfx::x11::RenderWindow::attach(nativeHandle);
        return check.has_value();
#else
        return false;
#endif
    }

    void destroy()
    {
        if (window != nullptr)
        {
            SDL_DestroyWindow(window);
            window = nullptr;
            nativeHandle = gfx::os::RenderWindow::WindowHandle{};
            SDL_PumpEvents();
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
            if (x11Display != nullptr)
            {
                ::XSync(x11Display, 0);
            }
            x11Display = nullptr;
#endif
        }
    }
};

using AvailableRenderSystems = typename decltype(+boost::hana::unpack(boost::hana::to_tuple(boost::hana::values(RenderSystemFactory::availableAPIs())),
                                                                      boost::hana::template_<std::tuple>))::type;

template <gfx::concepts::RenderSystem RS>
[[nodiscard]] auto tryCreateRenderSystem() -> std::optional<RS>
{
    if constexpr (std::default_initializable<RS>)
    {
        if constexpr (requires { RS::enumerateAdapters(); })
        {
            bool hasAdapter = false;
            for ([[maybe_unused]] auto const& adapter : RS::enumerateAdapters())
            {
                hasAdapter = true;
                break;
            }
            if (!hasAdapter)
            {
                return std::nullopt; // LCOV_EXCL_LINE
            }
        }
        return RS{};
    }
    else if constexpr (requires { RS::enumerateAdapters(); } && requires(typename RS::Adapter const& adapter) { RS::create(adapter); })
    {
        for (auto const& adapter : RS::enumerateAdapters())
        {
            auto created = RS::create(adapter);
            REQUIRE(created.has_value());
            return std::move(created).value();
        }
        return std::nullopt; // LCOV_EXCL_LINE
    }
    else
    {
        return std::nullopt;
    }
}

template <gfx::concepts::RenderWindow Window>
void verifyWrappedWindowLifecycle(Window& window, SdlHostWindow& host)
{
    REQUIRE(window.getHandle() == host.nativeHandle);
    REQUIRE(window.width() > 0u);
    REQUIRE(window.height() > 0u);
    REQUIRE(window.backingScaleFactor() >= 1.0);
    REQUIRE(window.drawableWidth() >= window.width());
    REQUIRE(window.drawableHeight() >= window.height());

    if constexpr (requires { window.context().getDC(); })
    {
        REQUIRE(window.context().getDC() != nullptr);
    }
    if constexpr (requires { window.context().getGL(); })
    {
        REQUIRE(window.context().getGL() != nullptr);
    }

    auto const resizeAndVerify = [&]()
    {
        host.resizeClient(420, 260);
        window.resize();
        auto const [clientWidth, clientHeight] = host.clientSize();
        REQUIRE(window.width() == static_cast<std::uint16_t>(clientWidth));
        REQUIRE(window.height() == static_cast<std::uint16_t>(clientHeight));
        REQUIRE(window.drawableWidth() >= window.width());
        REQUIRE(window.drawableHeight() >= window.height());
    };

    if constexpr (requires {
                      window.makeCurrent();
                      window.swapBuffers();
                      window.clearCurrent();
                  })
    {
        auto prev = window.makeCurrent();
        REQUIRE(prev.has_value());
        resizeAndVerify();
        window.swapBuffers();
        window.clearCurrent();
    }
    else if constexpr (requires {
                           window.context().enable();
                           window.context().disable();
                       })
    {
        auto prev = window.context().enable();
        REQUIRE(prev.has_value());
        resizeAndVerify();
        window.context().disable();
    }
    else
    {
        resizeAndVerify();
    }

    // Move construction transfers non-owning wrapper cleanly without touching host ownership
    Window moved(std::move(window));
    REQUIRE(moved.getHandle() == host.nativeHandle);
    REQUIRE(window.getHandle() == typename Window::WindowHandle{});
}

} // namespace

TEST_CASE("Morpheus platform RenderWindow wraps an externally owned SDL3 window across platforms", "[morpheus.external_window.sdl.platform]")
{
    if (!SdlTestRuntime::ensureInitialized())
    {
        SKIP("SDL3 video runtime could not be initialised"); // LCOV_EXCL_LINE
    }

    SdlHostWindow host("Morpheus SDL3 Host", 320, 200);
    REQUIRE(host.window != nullptr);
    REQUIRE(host.nativeHandle != gfx::os::RenderWindow::WindowHandle{});
    REQUIRE(host.isNativeHandleAlive());

    {
        auto wrappedResult = gfx::os::RenderWindow::attach(host.nativeHandle);
        INFO("gfx::os::RenderWindow::attach(external) error: " << (wrappedResult ? std::string{} : wrappedResult.error()));
        REQUIRE(wrappedResult.has_value());

        gfx::os::RenderWindow window(std::move(wrappedResult).value());
        REQUIRE(window.getHandle() == host.nativeHandle);
        REQUIRE(window.width() > 0u);
        REQUIRE(window.height() > 0u);
        REQUIRE(window.backingScaleFactor() >= 1.0);
        REQUIRE(window.drawableWidth() >= window.width());
        REQUIRE(window.drawableHeight() >= window.height());

        // Move construction transfers non-owning wrapper cleanly without touching host ownership
        gfx::os::RenderWindow moved(std::move(window));
        REQUIRE(moved.getHandle() == host.nativeHandle);
        REQUIRE(window.getHandle() == gfx::os::RenderWindow::WindowHandle{});
        REQUIRE(window.drawableWidth() == 0u);
        REQUIRE(window.drawableHeight() == 0u);
        window.resize();

        // Resizing the SDL3 host window is picked up by Morpheus::resize()
        host.resizeClient(480, 270);
        moved.resize();
        REQUIRE(moved.width() > 0u);
        REQUIRE(moved.height() > 0u);
        REQUIRE(moved.drawableWidth() >= moved.width());
        REQUIRE(moved.drawableHeight() >= moved.height());

        auto const [clientWidth, clientHeight] = host.clientSize();
        REQUIRE(moved.width() == static_cast<std::uint16_t>(clientWidth));
        REQUIRE(moved.height() == static_cast<std::uint16_t>(clientHeight));
    }

    // Destroying the Morpheus RenderWindow must NOT destroy the SDL3-owned native window
    REQUIRE(host.isNativeHandleAlive());
    auto const [aliveWidth, aliveHeight] = host.clientSize();
    REQUIRE(aliveWidth > 0);
    REQUIRE(aliveHeight > 0);

    // Re-wrapping the exact same external handle proves it remained completely intact
    {
        auto rewrapped = gfx::os::RenderWindow::attach(host.nativeHandle);
        REQUIRE(rewrapped.has_value());
        REQUIRE(rewrapped->getHandle() == host.nativeHandle);
    }
    REQUIRE(host.isNativeHandleAlive());

    // Also verify wrapping a second independent SDL3 window alongside the primary host window
    {
        SdlHostWindow secondary("Morpheus SDL3 Secondary", 200, 120);
        REQUIRE(secondary.window != nullptr);
        REQUIRE(secondary.nativeHandle != gfx::os::RenderWindow::WindowHandle{});
        REQUIRE(secondary.nativeHandle != host.nativeHandle);
        {
            auto wrappedSecondary = gfx::os::RenderWindow::attach(secondary.nativeHandle);
            REQUIRE(wrappedSecondary.has_value());
            REQUIRE(wrappedSecondary->getHandle() == secondary.nativeHandle);
            REQUIRE(wrappedSecondary->width() > 0u);
            REQUIRE(wrappedSecondary->height() > 0u);
        }
        // Destroying Morpheus wrapper leaves both SDL3 windows intact
        REQUIRE(secondary.isNativeHandleAlive());
        REQUIRE(host.isNativeHandleAlive());
    }

    host.destroy();
    REQUIRE_FALSE(host.isNativeHandleAlive());
}

TEMPLATE_LIST_TEST_CASE("Morpheus RenderSystem and Visualisation wrap an externally owned SDL3 window",
                        "[morpheus.external_window.sdl.render_system]",
                        AvailableRenderSystems)
{
    using RenderSystem = TestType;
    using Window = typename RenderSystem::Window;

    STATIC_REQUIRE(gfx::concepts::RenderSystem<RenderSystem>);
    STATIC_REQUIRE(gfx::concepts::RenderWindow<Window>);

    if (!SdlTestRuntime::ensureInitialized())
    {
        SKIP("SDL3 video runtime could not be initialised"); // LCOV_EXCL_LINE
    }

    constexpr bool canConstructRenderSystem =
        std::default_initializable<RenderSystem> || requires(typename RenderSystem::Adapter const& adapter) { RenderSystem::create(adapter); };

    if constexpr (canConstructRenderSystem)
    {
        auto renderSystem = tryCreateRenderSystem<RenderSystem>();
        if (!renderSystem.has_value())
        {
            SKIP("No usable graphics adapter available for " << RenderSystem::getGraphicsApi()); // LCOV_EXCL_LINE
        }

        SdlHostWindow host(std::string{"Morpheus SDL3 "} + std::string{RenderSystem::getGraphicsApi()} + " Host", 320, 200);
        REQUIRE(host.window != nullptr);
        REQUIRE(host.nativeHandle != gfx::os::RenderWindow::WindowHandle{});

        {
            auto windowResult = renderSystem->attachWindow(host.nativeHandle);
            INFO(RenderSystem::getGraphicsApi() << " attachWindow(external) error: " << (windowResult ? std::string{} : windowResult.error()));
            REQUIRE(windowResult.has_value());

            Window window(std::move(windowResult).value());
            verifyWrappedWindowLifecycle(window, host);
        }

        // External SDL3 window must still be alive after Morpheus window teardown
        REQUIRE(host.isNativeHandleAlive());

        // Wrap the same SDL3 window through the high-level Visualisation facade
        {
            auto visRenderSystem = tryCreateRenderSystem<RenderSystem>();
            REQUIRE(visRenderSystem.has_value());

            auto visualisation = Visualisation<RenderSystem>::attach(std::move(*visRenderSystem), host.nativeHandle);
            INFO("Visualisation<" << RenderSystem::getGraphicsApi()
                                  << ">::attach(external) error: " << (visualisation ? std::string{} : visualisation.error()));
            REQUIRE(visualisation.has_value());
        }

        // Passing a null external handle through Visualisation propagates the window creation error
        {
            auto visRenderSystem = tryCreateRenderSystem<RenderSystem>();
            REQUIRE(visRenderSystem.has_value());

            auto invalidVis = Visualisation<RenderSystem>::attach(std::move(*visRenderSystem), typename Window::WindowHandle{});
            REQUIRE_FALSE(invalidVis.has_value());
            REQUIRE_FALSE(invalidVis.error().empty());
        }

        REQUIRE(host.isNativeHandleAlive());
    }
    else
    {
        // RenderSystem::create() is not yet implemented for this backend (e.g. OpenGL 4);
        // exercise its RenderWindow directly against the externally owned SDL3 handle.
        SdlHostWindow host(std::string{"Morpheus SDL3 "} + std::string{RenderSystem::getGraphicsApi()} + " Host", 280, 180);
        REQUIRE(host.window != nullptr);
        REQUIRE(host.nativeHandle != gfx::os::RenderWindow::WindowHandle{});

        {
            auto windowResult = Window::attach(host.nativeHandle);
            INFO(RenderSystem::getGraphicsApi() << " RenderWindow::attach(external) error: " << (windowResult ? std::string{} : windowResult.error()));
            REQUIRE(windowResult.has_value());

            Window window(std::move(windowResult).value());
            verifyWrappedWindowLifecycle(window, host);
        }

        REQUIRE(host.isNativeHandleAlive());
    }
}

TEMPLATE_LIST_TEST_CASE("Visualisation forwards dynamic attachWindow during active run()",
                        "[morpheus.external_window.sdl.visualisation_dynamic]",
                        AvailableRenderSystems)
{
    using RenderSystem = TestType;

    constexpr bool canConstructRenderSystem =
        std::default_initializable<RenderSystem> || requires(typename RenderSystem::Adapter const& adapter) { RenderSystem::create(adapter); };

    if constexpr (!canConstructRenderSystem)
    {
        return;
    }
    else
    {
        if (!SdlTestRuntime::ensureInitialized())
        {
            SKIP("SDL3 video runtime could not be initialised"); // LCOV_EXCL_LINE
        }

        auto renderSystem = tryCreateRenderSystem<RenderSystem>();
        if (!renderSystem.has_value())
        {
            SKIP("No usable graphics adapter available for " << RenderSystem::getGraphicsApi()); // LCOV_EXCL_LINE
        }

        SdlHostWindow primary("Morpheus Vis Dynamic Primary", 240, 160);
        SdlHostWindow secondary("Morpheus Vis Dynamic Secondary", 200, 140);
        REQUIRE(primary.window != nullptr);
        REQUIRE(secondary.window != nullptr);
        auto const savedPrimaryHandle = primary.nativeHandle;
        auto const savedSecondaryHandle = secondary.nativeHandle;

        auto visResult = Visualisation<RenderSystem>::attach(std::move(*renderSystem), primary.nativeHandle);
        REQUIRE(visResult.has_value());
        Visualisation<RenderSystem> vis(std::move(*visResult));
        REQUIRE(vis.windowCount() == 1u);

        int primaryTicks = 0;
        int secondaryTicks = 0;
        bool callbackMutationRejectedWhileRunning = false;
        bool secondaryAttached = false;
        bool destroyedHosts = false;
        constexpr int maxTicksAfterDestroy = 10000;

        auto const describeHandles = [&]() -> std::string
        {
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
            auto const pAlive = gfx::x11::RenderWindow::attach(savedPrimaryHandle).has_value();
            auto const sAlive = gfx::x11::RenderWindow::attach(savedSecondaryHandle).has_value();
            return "primaryAlive=" + std::string(pAlive ? "true" : "false") + ", secondaryAlive=" + std::string(sAlive ? "true" : "false");
#else
            (void)savedPrimaryHandle;
            (void)savedSecondaryHandle;
            return "";
#endif
        };

        REQUIRE(vis.setWindowUpdateCallback(0u,
                                            [&]
                                            {
                                                ++primaryTicks;
                                                if (destroyedHosts && primaryTicks > maxTicksAfterDestroy)
                                                {
                                                    FAIL("vis.run() did not exit after host destruction (primaryTicks="
                                                         << primaryTicks << ", secondaryTicks=" << secondaryTicks << ", windowCount=" << vis.windowCount()
                                                         << ", " << describeHandles() << ")");
                                                }
                                                if (!secondaryAttached)
                                                {
                                                    callbackMutationRejectedWhileRunning = !vis.setWindowUpdateCallback(0u, {});
                                                    auto added = vis.attachWindow(secondary.nativeHandle,
                                                                                  {},
                                                                                  [&]
                                                                                  {
                                                                                      ++secondaryTicks;
                                                                                      if (destroyedHosts && secondaryTicks > maxTicksAfterDestroy)
                                                                                      {
                                                                                          FAIL("vis.run() did not exit after host destruction (primaryTicks="
                                                                                               << primaryTicks << ", secondaryTicks=" << secondaryTicks
                                                                                               << ", windowCount=" << vis.windowCount() << ", "
                                                                                               << describeHandles() << ")");
                                                                                      }
                                                                                      if (secondaryTicks >= 2 && !destroyedHosts)
                                                                                      {
                                                                                          secondary.destroy();
                                                                                          primary.destroy();
                                                                                          destroyedHosts = true;
                                                                                      }
                                                                                  });
                                                    REQUIRE(added.has_value());
                                                    REQUIRE(*added == 1u);
                                                    secondaryAttached = true;
                                                }
                                            }));

        vis.run();

        REQUIRE(primaryTicks >= 1);
        REQUIRE(secondaryAttached);
        REQUIRE(callbackMutationRejectedWhileRunning);
        REQUIRE(secondaryTicks >= 2);
        REQUIRE(vis.windowCount() == 2u);
    }
}

} // namespace morpheus::vis::test
