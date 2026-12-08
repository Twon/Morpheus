#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/platform/concepts/render_system.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>
#include <morpheus/gfx/platform/os.hpp>
#include <morpheus/vis/visualisation.hpp>

#include <boost/hana.hpp>

#include <catch2/catch_all.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <wx/app.h>
#include <wx/frame.h>
#include <wx/init.h>
#include <wx/panel.h>

#include <concepts>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
extern "C" {
struct _GtkWidget;
struct _GdkWindow;
struct _GdkDisplay;

void gtk_widget_realize(_GtkWidget* widget);
auto gtk_widget_get_window(_GtkWidget* widget) -> _GdkWindow*;
void gdk_window_resize(_GdkWindow* window, int width, int height);
auto gdk_window_get_display(_GdkWindow* window) -> _GdkDisplay*;
void gdk_display_sync(_GdkDisplay* display);
auto gdk_x11_window_get_xid(_GdkWindow* window) -> unsigned long;
}
#endif

namespace morpheus::vis::test
{

namespace
{

class TestWxApp final : public wxApp
{
public:
    void flushPending()
    {
        ProcessPendingEvents();
        DeletePendingObjects();
    }
};

class WxTestRuntime
{
public:
    static auto ensureInitialized() -> bool { return instance().initialize(); }

    static void flushPending()
    {
        if (auto* const app = dynamic_cast<TestWxApp*>(wxTheApp); app != nullptr)
        {
            app->flushPending();
        }
    }

    static void shutdown() noexcept { instance().cleanup(); }

private:
    static auto instance() -> WxTestRuntime&
    {
        static WxTestRuntime runtime;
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
        ::setenv("GDK_BACKEND", "x11", 0);
        ::setenv("NO_AT_BRIDGE", "1", 0);
#endif

        auto* const app = new TestWxApp();
        wxApp::SetInstance(app);
        if (!wxInitialize())
        {
            // LCOV_EXCL_START
            if (wxTheApp == app)
            {
                wxApp::SetInstance(nullptr);
                delete app;
            }
            return false;
            // LCOV_EXCL_STOP
        }
        if (wxTheApp != nullptr)
        {
            wxTheApp->SetExitOnFrameDelete(false);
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
        flushPending();
        wxUninitialize();
        mInitialized = false;
    }

    bool mAttempted = false;
    bool mInitialized = false;
};

class WxTestSessionListener final : public Catch::EventListenerBase
{
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testRunEnded(Catch::TestRunStats const& /*stats*/) override { WxTestRuntime::shutdown(); }
};

CATCH_REGISTER_LISTENER(WxTestSessionListener)

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
[[nodiscard]] auto extractNativeHandle(wxWindow* const window, _GdkDisplay** const outDisplay = nullptr) -> gfx::os::RenderWindow::WindowHandle
{
    if (auto* const gtkWidget = reinterpret_cast<_GtkWidget*>(window->GetHandle()); gtkWidget != nullptr)
    {
        gtk_widget_realize(gtkWidget);
        if (_GdkWindow* const gdkWindow = gtk_widget_get_window(gtkWidget); gdkWindow != nullptr)
        {
            if (_GdkDisplay* const dpy = gdk_window_get_display(gdkWindow); dpy != nullptr)
            {
                if (outDisplay != nullptr)
                {
                    *outDisplay = dpy;
                }
                gdk_display_sync(dpy);
            }
            return static_cast<gfx::os::RenderWindow::WindowHandle>(gdk_x11_window_get_xid(gdkWindow));
        }
    }
    return {}; // LCOV_EXCL_LINE
}
#else
[[nodiscard]] auto extractNativeHandle(wxWindow* const window) -> gfx::os::RenderWindow::WindowHandle
{
    return static_cast<gfx::os::RenderWindow::WindowHandle>(window->GetHandle());
}
#endif

struct WxHostWindow
{
    wxFrame* frame = nullptr;
    gfx::os::RenderWindow::WindowHandle nativeHandle{};
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    _GdkDisplay* gdkDisplay = nullptr;
#endif

    WxHostWindow(std::string const& title, int const width, int const height)
    {
        frame = new wxFrame(nullptr, wxID_ANY, wxString::FromUTF8(title.data(), title.size()), wxDefaultPosition, wxDefaultSize);
        frame->SetClientSize(width, height);

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        nativeHandle = extractNativeHandle(frame, &gdkDisplay);
#else
        nativeHandle = extractNativeHandle(frame);
#endif
    }

    WxHostWindow(WxHostWindow const&) = delete;
    auto operator=(WxHostWindow const&) -> WxHostWindow& = delete;

    ~WxHostWindow() { destroy(); }

    void resizeClient(int const width, int const height)
    {
        if (frame == nullptr)
        {
            return; // LCOV_EXCL_LINE
        }
        frame->SetClientSize(width, height);
        if (wxTheApp != nullptr)
        {
            wxTheApp->ProcessPendingEvents();
            wxTheApp->Yield(true);
        }
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        // GTK3 defers X11 ConfigureWindow updates for unmapped top-level windows until shown;
        // resize the realized GdkWindow directly so XGetWindowAttributes reflects the new size under Xvfb.
        if (auto* const gtkWidget = reinterpret_cast<_GtkWidget*>(frame->GetHandle()); gtkWidget != nullptr)
        {
            if (_GdkWindow* const gdkWindow = gtk_widget_get_window(gtkWidget); gdkWindow != nullptr)
            {
                auto const clientSize = frame->GetClientSize();
                if (clientSize.GetWidth() > 0 && clientSize.GetHeight() > 0)
                {
                    gdk_window_resize(gdkWindow, clientSize.GetWidth(), clientSize.GetHeight());
                }
            }
        }
        if (gdkDisplay != nullptr)
        {
            gdk_display_sync(gdkDisplay);
        }
#endif
    }

    [[nodiscard]] auto isNativeHandleAlive() const -> bool
    {
        if (frame == nullptr || nativeHandle == gfx::os::RenderWindow::WindowHandle{})
        {
            return false;
        }
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
        return ::IsWindow(nativeHandle) != 0 && static_cast<HWND>(frame->GetHandle()) == nativeHandle;
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
        return static_cast<gfx::os::RenderWindow::WindowHandle>(frame->GetHandle()) == nativeHandle;
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        if (gdkDisplay != nullptr)
        {
            gdk_display_sync(gdkDisplay);
        }
        auto check = gfx::x11::RenderWindow::create(nativeHandle);
        return check.has_value();
#else
        return false;
#endif
    }

    void destroy()
    {
        if (frame != nullptr)
        {
            frame->Destroy();
            frame = nullptr;
            nativeHandle = gfx::os::RenderWindow::WindowHandle{};
            WxTestRuntime::flushPending();
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
            if (gdkDisplay != nullptr)
            {
                gdk_display_sync(gdkDisplay);
            }
            gdkDisplay = nullptr;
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
void verifyWrappedWindowLifecycle(Window& window, WxHostWindow& host)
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
        auto const clientSize = host.frame->GetClientSize();
        REQUIRE(window.width() == static_cast<std::uint16_t>(clientSize.GetWidth()));
        REQUIRE(window.height() == static_cast<std::uint16_t>(clientSize.GetHeight()));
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

using AvailableRenderSystems = typename decltype(+boost::hana::unpack(
    boost::hana::to_tuple(boost::hana::values(RenderSystemFactory::availableAPIs())), boost::hana::template_<std::tuple>))::type;

template <gfx::concepts::RenderSystem RS>
[[nodiscard]] auto tryCreateRenderSystem() -> std::optional<RS>
{
    if constexpr (std::default_initializable<RS>)
    {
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
void verifyWrappedWindowLifecycle(Window& window, WxHostWindow& host)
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
        auto const clientSize = host.frame->GetClientSize();
        REQUIRE(window.width() == static_cast<std::uint16_t>(clientSize.GetWidth()));
        REQUIRE(window.height() == static_cast<std::uint16_t>(clientSize.GetHeight()));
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

TEST_CASE("Morpheus platform RenderWindow wraps an externally owned wxWidgets window across platforms", "[morpheus.external_window.wx.platform]")
{
    if (!WxTestRuntime::ensureInitialized())
    {
        return; // LCOV_EXCL_LINE
    }

    WxHostWindow host("Morpheus wxWidgets Host", 320, 200);
    REQUIRE(host.frame != nullptr);
    REQUIRE(host.nativeHandle != gfx::os::RenderWindow::WindowHandle{});
    REQUIRE(host.isNativeHandleAlive());

    {
        auto wrappedResult = gfx::os::RenderWindow::create(host.nativeHandle);
        INFO("gfx::os::RenderWindow::create(external) error: " << (wrappedResult ? std::string{} : wrappedResult.error()));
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

        // Resizing the wxWidgets host window is picked up by Morpheus::resize()
        host.resizeClient(480, 270);
        moved.resize();
        REQUIRE(moved.width() > 0u);
        REQUIRE(moved.height() > 0u);
        REQUIRE(moved.drawableWidth() >= moved.width());
        REQUIRE(moved.drawableHeight() >= moved.height());

        auto const clientSize = host.frame->GetClientSize();
        REQUIRE(moved.width() == static_cast<std::uint16_t>(clientSize.GetWidth()));
        REQUIRE(moved.height() == static_cast<std::uint16_t>(clientSize.GetHeight()));
    }

    // Destroying the Morpheus RenderWindow must NOT destroy the wxWidgets-owned native window
    REQUIRE(host.isNativeHandleAlive());
    REQUIRE(host.frame->GetClientSize().GetWidth() > 0);
    REQUIRE(host.frame->GetClientSize().GetHeight() > 0);

    // Re-wrapping the exact same external handle proves it remained completely intact
    {
        auto rewrapped = gfx::os::RenderWindow::create(host.nativeHandle);
        REQUIRE(rewrapped.has_value());
        REQUIRE(rewrapped->getHandle() == host.nativeHandle);
    }
    REQUIRE(host.isNativeHandleAlive());

    // Also verify wrapping an embedded child wxPanel inside a wxFrame (typical viewport widget layout)
    {
        auto* const panel = new wxPanel(host.frame, wxID_ANY, wxDefaultPosition, wxSize(200, 120));
        REQUIRE(panel != nullptr);
        auto const panelHandle = extractNativeHandle(panel);
        REQUIRE(panelHandle != gfx::os::RenderWindow::WindowHandle{});
        {
            auto wrappedPanel = gfx::os::RenderWindow::create(panelHandle);
            REQUIRE(wrappedPanel.has_value());
            REQUIRE(wrappedPanel->getHandle() == panelHandle);
            REQUIRE(wrappedPanel->width() > 0u);
            REQUIRE(wrappedPanel->height() > 0u);
        }
        // Destroying Morpheus wrapper leaves both the wxPanel and its parent wxFrame intact
        REQUIRE(host.isNativeHandleAlive());
    }

    host.destroy();
    REQUIRE_FALSE(host.isNativeHandleAlive());
}

TEMPLATE_LIST_TEST_CASE("Morpheus RenderSystem and Visualisation wrap an externally owned wxWidgets window",
                        "[morpheus.external_window.wx.render_system]",
                        AvailableRenderSystems)
{
    using RenderSystem = TestType;
    using Window = typename RenderSystem::Window;

    STATIC_REQUIRE(gfx::concepts::RenderSystem<RenderSystem>);
    STATIC_REQUIRE(gfx::concepts::RenderWindow<Window>);

    if (!WxTestRuntime::ensureInitialized())
    {
        return; // LCOV_EXCL_LINE
    }

    constexpr bool canConstructRenderSystem =
        std::default_initializable<RenderSystem> || requires(typename RenderSystem::Adapter const& adapter) { RenderSystem::create(adapter); };

    if constexpr (canConstructRenderSystem)
    {
        auto renderSystem = tryCreateRenderSystem<RenderSystem>();
        if (!renderSystem.has_value())
        {
            return; // LCOV_EXCL_LINE
        }

        WxHostWindow host(std::string{"Morpheus wxWidgets "} + std::string{RenderSystem::getGraphicsApi()} + " Host", 320, 200);
        REQUIRE(host.frame != nullptr);
        REQUIRE(host.nativeHandle != gfx::os::RenderWindow::WindowHandle{});

        {
            auto windowResult = renderSystem->createWindow(host.nativeHandle);
            INFO(RenderSystem::getGraphicsApi() << " createWindow(external) error: " << (windowResult ? std::string{} : windowResult.error()));
            REQUIRE(windowResult.has_value());

            Window window(std::move(windowResult).value());
            verifyWrappedWindowLifecycle(window, host);
        }

        // External wxWidgets window must still be alive after Morpheus window teardown
        REQUIRE(host.isNativeHandleAlive());

        // Wrap the same wxWidgets window through the high-level Visualisation facade
        {
            auto visRenderSystem = tryCreateRenderSystem<RenderSystem>();
            REQUIRE(visRenderSystem.has_value());

            auto visualisation = Visualisation<RenderSystem>::create(std::move(*visRenderSystem), host.nativeHandle);
            INFO("Visualisation<" << RenderSystem::getGraphicsApi()
                                  << ">::create(external) error: " << (visualisation ? std::string{} : visualisation.error()));
            REQUIRE(visualisation.has_value());
        }

        // Passing a null external handle through Visualisation propagates the window creation error
        {
            auto visRenderSystem = tryCreateRenderSystem<RenderSystem>();
            REQUIRE(visRenderSystem.has_value());

            auto invalidVis = Visualisation<RenderSystem>::create(std::move(*visRenderSystem), typename Window::WindowHandle{});
            REQUIRE_FALSE(invalidVis.has_value());
            REQUIRE_FALSE(invalidVis.error().empty());
        }

        REQUIRE(host.isNativeHandleAlive());
    }
    else
    {
        // RenderSystem::create() is not yet implemented for this backend (e.g. OpenGL 4);
        // exercise its RenderWindow directly against the externally owned wxWidgets handle.
        WxHostWindow host(std::string{"Morpheus wxWidgets "} + std::string{RenderSystem::getGraphicsApi()} + " Host", 280, 180);
        REQUIRE(host.frame != nullptr);
        REQUIRE(host.nativeHandle != gfx::os::RenderWindow::WindowHandle{});

        {
            auto windowResult = Window::create(host.nativeHandle);
            INFO(RenderSystem::getGraphicsApi() << " Window::create(external) error: " << (windowResult ? std::string{} : windowResult.error()));
            REQUIRE(windowResult.has_value());

            Window window(std::move(windowResult).value());
            verifyWrappedWindowLifecycle(window, host);
        }

        REQUIRE(host.isNativeHandleAlive());
    }
}

} // namespace morpheus::vis::test
