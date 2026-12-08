#include <morpheus/core/base/platform.hpp>
#include <morpheus/gfx/platform/os.hpp>
#include <morpheus/vis/visualisation.hpp>

#if (MORPHEUS_RENDER_SYSTEM_VULKAN)
    #include <morpheus/gfx/vulkan/render_system.hpp>
#endif

#if (MORPHEUS_RENDER_SYSTEM_METAL)
    #include <morpheus/gfx/metal/render_system.hpp>
#endif

#if (MORPHEUS_RENDER_SYSTEM_OPENGL4)
    #if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
        #include <morpheus/gfx/gl4/agl/render_window.hpp>
    #elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
        #include <morpheus/gfx/gl4/wgl/render_window.hpp>
    #endif
#endif

#include <catch2/catch_all.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <wx/app.h>
#include <wx/frame.h>
#include <wx/init.h>
#include <wx/panel.h>

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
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

#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
        nativeHandle = static_cast<HWND>(frame->GetHandle());
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
        nativeHandle = static_cast<gfx::os::RenderWindow::WindowHandle>(frame->GetHandle());
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        auto* const gtkWidget = reinterpret_cast<_GtkWidget*>(frame->GetHandle());
        if (gtkWidget != nullptr)
        {
            gtk_widget_realize(gtkWidget);
            if (_GdkWindow* const gdkWindow = gtk_widget_get_window(gtkWidget); gdkWindow != nullptr)
            {
                gdkDisplay = gdk_window_get_display(gdkWindow);
                if (gdkDisplay != nullptr)
                {
                    gdk_display_sync(gdkDisplay);
                }
                nativeHandle = static_cast<gfx::os::RenderWindow::WindowHandle>(gdk_x11_window_get_xid(gdkWindow));
            }
        }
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
        gfx::os::RenderWindow::WindowHandle panelHandle{};
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
        panelHandle = static_cast<HWND>(panel->GetHandle());
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
        panelHandle = static_cast<gfx::os::RenderWindow::WindowHandle>(panel->GetHandle());
#elif (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
        if (auto* const gtkPanel = reinterpret_cast<_GtkWidget*>(panel->GetHandle()); gtkPanel != nullptr)
        {
            gtk_widget_realize(gtkPanel);
            if (_GdkWindow* const gdkPanelWin = gtk_widget_get_window(gtkPanel); gdkPanelWin != nullptr)
            {
                if (_GdkDisplay* const dpy = gdk_window_get_display(gdkPanelWin); dpy != nullptr)
                {
                    gdk_display_sync(dpy);
                }
                panelHandle = static_cast<gfx::os::RenderWindow::WindowHandle>(gdk_x11_window_get_xid(gdkPanelWin));
            }
        }
#endif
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

#if (MORPHEUS_RENDER_SYSTEM_VULKAN)
TEST_CASE("Morpheus Vulkan RenderSystem and Visualisation wrap an externally owned wxWidgets window", "[morpheus.external_window.wx.vulkan]")
{
    if (!WxTestRuntime::ensureInitialized())
    {
        return; // LCOV_EXCL_LINE
    }

    auto const adapters = gfx::vulkan::RenderSystem::enumerateAdapters();
    if (adapters.empty())
    {
        return; // LCOV_EXCL_LINE
    }

    WxHostWindow host("Morpheus wxWidgets Vulkan Host", 320, 200);
    REQUIRE(host.frame != nullptr);
    REQUIRE(host.nativeHandle != gfx::os::RenderWindow::WindowHandle{});

    {
        auto renderSystem = gfx::vulkan::RenderSystem::create(adapters.front());
        REQUIRE(renderSystem.has_value());

        auto vkWindowResult = renderSystem->createWindow(host.nativeHandle);
        INFO("Vulkan createWindow(external) error: " << (vkWindowResult ? std::string{} : vkWindowResult.error()));
        REQUIRE(vkWindowResult.has_value());

        gfx::vulkan::RenderWindow vkWindow(std::move(vkWindowResult).value());
        REQUIRE(vkWindow.getHandle() == host.nativeHandle);
        REQUIRE(vkWindow.width() > 0u);
        REQUIRE(vkWindow.height() > 0u);
        REQUIRE(vkWindow.drawableWidth() >= vkWindow.width());
        REQUIRE(vkWindow.drawableHeight() >= vkWindow.height());

        host.resizeClient(420, 260);
        vkWindow.resize();
        auto const clientSize = host.frame->GetClientSize();
        REQUIRE(vkWindow.width() == static_cast<std::uint16_t>(clientSize.GetWidth()));
        REQUIRE(vkWindow.height() == static_cast<std::uint16_t>(clientSize.GetHeight()));

        gfx::vulkan::RenderWindow moved(std::move(vkWindow));
        REQUIRE(moved.getHandle() == host.nativeHandle);
        REQUIRE(vkWindow.getHandle() == gfx::vulkan::RenderWindow::WindowHandle{});
    }

    // External wxWidgets window must still be alive after Vulkan surface + Morpheus window teardown
    REQUIRE(host.isNativeHandleAlive());

    // Wrap the same wxWidgets window through the high-level Visualisation facade
    {
        auto renderSystem = gfx::vulkan::RenderSystem::create(adapters.front());
        REQUIRE(renderSystem.has_value());

        auto visualisation = Visualisation<gfx::vulkan::RenderSystem>::create(std::move(renderSystem).value(), host.nativeHandle);
        INFO("Visualisation<Vulkan>::create(external) error: " << (visualisation ? std::string{} : visualisation.error()));
        REQUIRE(visualisation.has_value());
    }

    // Passing a null external handle through Visualisation propagates the window creation error
    {
        auto renderSystem = gfx::vulkan::RenderSystem::create(adapters.front());
        REQUIRE(renderSystem.has_value());

        auto invalidVis = Visualisation<gfx::vulkan::RenderSystem>::create(std::move(renderSystem).value(), gfx::vulkan::RenderWindow::WindowHandle{});
        REQUIRE_FALSE(invalidVis.has_value());
        REQUIRE_FALSE(invalidVis.error().empty());
    }

    REQUIRE(host.isNativeHandleAlive());
}
#endif

#if (MORPHEUS_RENDER_SYSTEM_METAL)
TEST_CASE("Morpheus Metal RenderSystem and Visualisation wrap an externally owned wxWidgets window", "[morpheus.external_window.wx.metal]")
{
    if (!WxTestRuntime::ensureInitialized())
    {
        return; // LCOV_EXCL_LINE
    }

    WxHostWindow host("Morpheus wxWidgets Metal Host", 320, 200);
    REQUIRE(host.frame != nullptr);
    REQUIRE(host.nativeHandle != nullptr);

    {
        gfx::metal::RenderSystem const renderSystem;
        auto metalWindowResult = renderSystem.createWindow(host.nativeHandle);
        INFO("Metal createWindow(external) error: " << (metalWindowResult ? std::string{} : metalWindowResult.error()));
        REQUIRE(metalWindowResult.has_value());

        gfx::metal::RenderWindow metalWindow(std::move(metalWindowResult).value());
        REQUIRE(metalWindow.getHandle() == host.nativeHandle);
        REQUIRE(metalWindow.width() == 320u);
        REQUIRE(metalWindow.height() == 200u);
        REQUIRE(metalWindow.backingScaleFactor() >= 1.0);
        REQUIRE(metalWindow.drawableWidth() >= metalWindow.width());
        REQUIRE(metalWindow.drawableHeight() >= metalWindow.height());

        host.resizeClient(400, 250);
        metalWindow.resize();
        REQUIRE(metalWindow.width() == 400u);
        REQUIRE(metalWindow.height() == 250u);
    }

    REQUIRE(host.isNativeHandleAlive());

    {
        auto visualisation = Visualisation<gfx::metal::RenderSystem>::create(gfx::metal::RenderSystem{}, host.nativeHandle);
        INFO("Visualisation<Metal>::create(external) error: " << (visualisation ? std::string{} : visualisation.error()));
        REQUIRE(visualisation.has_value());

        auto invalidVis = Visualisation<gfx::metal::RenderSystem>::create(gfx::metal::RenderSystem{}, nullptr);
        REQUIRE_FALSE(invalidVis.has_value());
        REQUIRE_FALSE(invalidVis.error().empty());
    }

    REQUIRE(host.isNativeHandleAlive());
}
#endif

#if (MORPHEUS_RENDER_SYSTEM_OPENGL4) && (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_APPLE)
TEST_CASE("Morpheus OpenGL 4 AGL RenderWindow wraps an externally owned wxWidgets window", "[morpheus.external_window.wx.gl4.agl]")
{
    if (!WxTestRuntime::ensureInitialized())
    {
        return; // LCOV_EXCL_LINE
    }

    WxHostWindow host("Morpheus wxWidgets AGL Host", 280, 180);
    REQUIRE(host.frame != nullptr);
    REQUIRE(host.nativeHandle != nullptr);

    {
        auto aglWindowResult = gfx::gl4::agl::RenderWindow::create(host.nativeHandle);
        INFO("AGL create(external) error: " << (aglWindowResult ? std::string{} : aglWindowResult.error()));
        REQUIRE(aglWindowResult.has_value());

        gfx::gl4::agl::RenderWindow aglWindow(std::move(aglWindowResult).value());
        REQUIRE(aglWindow.getHandle() == host.nativeHandle);
        REQUIRE(aglWindow.width() == 280u);
        REQUIRE(aglWindow.height() == 180u);
        REQUIRE(aglWindow.context().getGL() != nullptr);

        auto prev = aglWindow.makeCurrent();
        REQUIRE(prev.has_value());

        host.resizeClient(360, 220);
        aglWindow.resize();
        REQUIRE(aglWindow.width() == 360u);
        REQUIRE(aglWindow.height() == 220u);

        gl::glClearColor(0.1f, 0.2f, 0.3f, 1.0f);
        gl::glClear(static_cast<gl::ClearBufferMask>(GL_COLOR_BUFFER_BIT));
        REQUIRE(gl::glGetError() == static_cast<gl::GLenum>(GL_NO_ERROR));
        aglWindow.swapBuffers();
        aglWindow.clearCurrent();
    }

    REQUIRE(host.isNativeHandleAlive());
}
#endif

#if (MORPHEUS_RENDER_SYSTEM_OPENGL4) && (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_PC_WINDOWS)
TEST_CASE("Morpheus OpenGL 4 WGL RenderWindow wraps an externally owned wxWidgets window", "[morpheus.external_window.wx.gl4.wgl]")
{
    if (!WxTestRuntime::ensureInitialized())
    {
        return; // LCOV_EXCL_LINE
    }

    WxHostWindow host("Morpheus wxWidgets WGL Host", 280, 180);
    REQUIRE(host.frame != nullptr);
    REQUIRE(host.nativeHandle != nullptr);

    {
        auto wglWindowResult = gfx::gl4::wgl::RenderWindow::create(host.nativeHandle);
        INFO("WGL create(external) error: " << (wglWindowResult ? std::string{} : wglWindowResult.error()));
        REQUIRE(wglWindowResult.has_value());

        gfx::gl4::wgl::RenderWindow wglWindow(std::move(wglWindowResult).value());
        REQUIRE(wglWindow.getHandle() == host.nativeHandle);
        REQUIRE(wglWindow.width() == 280u);
        REQUIRE(wglWindow.height() == 180u);
        REQUIRE(wglWindow.context().getDC() != nullptr);
        REQUIRE(wglWindow.context().getGL() != nullptr);

        auto prev = wglWindow.context().enable();
        REQUIRE(prev.has_value());

        host.resizeClient(360, 220);
        wglWindow.resize();
        REQUIRE(wglWindow.width() == 360u);
        REQUIRE(wglWindow.height() == 220u);

        wglWindow.context().disable();
    }

    REQUIRE(host.isNativeHandleAlive());
}
#endif

} // namespace morpheus::vis::test
