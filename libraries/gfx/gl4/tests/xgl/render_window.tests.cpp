#include <morpheus/gfx/gl4/render_system.hpp>
#include <morpheus/gfx/gl4/traits.hpp>
#include <morpheus/gfx/gl4/xgl/detail/context.hpp>
#include <morpheus/gfx/gl4/xgl/detail/render_window.hpp>
#include <morpheus/gfx/gl4/xgl/render_window.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>
#include <morpheus/gfx/platform/window_loop.hpp>
#include <morpheus/gfx/platform/x11/primitives.hpp>

#include <catch2/catch_all.hpp>

#include <array>
#include <concepts>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <GL/glx.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

namespace morpheus::gfx::gl4::xgl
{

namespace
{

[[nodiscard]] auto hasDisplay() noexcept -> bool
{
    char const* const displayEnv = std::getenv("DISPLAY");
    return displayEnv != nullptr && displayEnv[0] != '\0';
}

auto clearCurrentGlxContext() noexcept -> void
{
    if (::Display* const currentDisplay = glXGetCurrentDisplay(); currentDisplay != nullptr)
    {
        glXMakeContextCurrent(currentDisplay, None, None, nullptr); // LCOV_EXCL_LINE
    }
}

[[nodiscard]] auto findAttributeValue(std::span<Context::PixelFormatAttribute const> const attributes, Context::PixelFormatAttribute const key)
    -> std::optional<Context::PixelFormatAttribute>
{
    for (std::size_t i = 0u; i + 1u < attributes.size() && attributes[i] != None; i += 2u)
    {
        if (attributes[i] == key)
        {
            return attributes[i + 1u];
        }
    }
    return std::nullopt;
}

[[nodiscard]] auto hiddenWindowConfig(std::string title = "XGL Test Window", std::uint16_t const width = 320u, std::uint16_t const height = 240u)
    -> RenderWindow::Config
{
    RenderWindow::Config config;
    config.windowName = std::move(title);
    config.width = width;
    config.height = height;
    config.colourDepth = 32u;
    config.visible = false;
    config.fullScreen = false;
    return config;
}

[[nodiscard]] auto defaultWindowAttributes() noexcept -> std::array<Context::PixelFormatAttribute, 21>
{
    return {
        GLX_X_RENDERABLE,
        True,
        GLX_DRAWABLE_TYPE,
        GLX_WINDOW_BIT,
        GLX_RENDER_TYPE,
        GLX_RGBA_BIT,
        GLX_X_VISUAL_TYPE,
        GLX_TRUE_COLOR,
        GLX_RED_SIZE,
        8,
        GLX_GREEN_SIZE,
        8,
        GLX_BLUE_SIZE,
        8,
        GLX_DEPTH_SIZE,
        24,
        GLX_STENCIL_SIZE,
        8,
        GLX_DOUBLEBUFFER,
        True,
        None,
    };
}

} // namespace

TEST_CASE("XGL RenderWindow satisfies concepts and type traits", "[morpheus.gfx.gl4.xgl.render_window.traits]")
{
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderWindow>);
    STATIC_REQUIRE(gfx::concepts::RenderWindow<gfx::x11::RenderWindow>);
    STATIC_REQUIRE(std::same_as<gl4::GL4Traits::RenderWindow, RenderWindow>);
    STATIC_REQUIRE(std::same_as<gl4::RenderSystem<gl4::GL4Traits>::RenderWindow, RenderWindow>);
    STATIC_REQUIRE(std::same_as<gl4::RenderSystem<gl4::GL4Traits>::Window, RenderWindow>);

    STATIC_REQUIRE_FALSE(std::copy_constructible<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_destructible_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<RenderWindow&&, RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<gfx::x11::RenderWindow&&, gfx::x11::RenderWindow>);
}

TEST_CASE("XGL FBConfig attribute builder maps WindowConfig and FBConfigOptions", "[morpheus.gfx.gl4.xgl.render_window.pixel_format]")
{
    SECTION("Default WindowConfig builds a double-buffered TrueColor RGB888 GLX attribute list")
    {
        gfx::WindowConfig const config;
        auto const attrs = detail::buildFBConfigAttributes(config);

        REQUIRE_FALSE(attrs.empty());
        REQUIRE((attrs.size() % 2u) == 1u);
        REQUIRE(attrs.back() == None);
        REQUIRE(detail::normaliseFBConfigAttributes(attrs).has_value());
        REQUIRE(findAttributeValue(attrs, GLX_X_RENDERABLE) == True);
        REQUIRE(findAttributeValue(attrs, GLX_DRAWABLE_TYPE) == GLX_WINDOW_BIT);
        REQUIRE(findAttributeValue(attrs, GLX_RENDER_TYPE) == GLX_RGBA_BIT);
        REQUIRE(findAttributeValue(attrs, GLX_X_VISUAL_TYPE) == GLX_TRUE_COLOR);
        REQUIRE(findAttributeValue(attrs, GLX_RED_SIZE) == 8);
        REQUIRE(findAttributeValue(attrs, GLX_GREEN_SIZE) == 8);
        REQUIRE(findAttributeValue(attrs, GLX_BLUE_SIZE) == 8);
        REQUIRE_FALSE(findAttributeValue(attrs, GLX_ALPHA_SIZE).has_value());
        REQUIRE(findAttributeValue(attrs, GLX_DEPTH_SIZE) == 24);
        REQUIRE(findAttributeValue(attrs, GLX_STENCIL_SIZE) == 8);
        REQUIRE(findAttributeValue(attrs, GLX_DOUBLEBUFFER) == True);
        REQUIRE_FALSE(findAttributeValue(attrs, GLX_SAMPLE_BUFFERS).has_value());
        REQUIRE_FALSE(findAttributeValue(attrs, GLX_SAMPLES).has_value());
    }

    SECTION("24-bit, 16-bit, 15-bit, and 0-bit colour depths map appropriately")
    {
        gfx::WindowConfig config24;
        config24.colourDepth = 24u;
        auto const attrs24 = detail::buildFBConfigAttributes(config24);
        REQUIRE(findAttributeValue(attrs24, GLX_RED_SIZE) == 8);
        REQUIRE(findAttributeValue(attrs24, GLX_GREEN_SIZE) == 8);
        REQUIRE(findAttributeValue(attrs24, GLX_BLUE_SIZE) == 8);

        gfx::WindowConfig config16;
        config16.colourDepth = 16u;
        auto const attrs16 = detail::buildFBConfigAttributes(config16);
        REQUIRE(findAttributeValue(attrs16, GLX_RED_SIZE) == 5);
        REQUIRE(findAttributeValue(attrs16, GLX_GREEN_SIZE) == 6);
        REQUIRE(findAttributeValue(attrs16, GLX_BLUE_SIZE) == 5);

        gfx::WindowConfig config15;
        config15.colourDepth = 15u;
        auto const attrs15 = detail::buildFBConfigAttributes(config15);
        REQUIRE(findAttributeValue(attrs15, GLX_RED_SIZE) == 5);
        REQUIRE(findAttributeValue(attrs15, GLX_GREEN_SIZE) == 5);
        REQUIRE(findAttributeValue(attrs15, GLX_BLUE_SIZE) == 5);

        gfx::WindowConfig config0;
        config0.colourDepth = 0u;
        auto const attrs0 = detail::buildFBConfigAttributes(config0);
        REQUIRE(findAttributeValue(attrs0, GLX_RED_SIZE) == 8);
        REQUIRE(findAttributeValue(attrs0, GLX_GREEN_SIZE) == 8);
        REQUIRE(findAttributeValue(attrs0, GLX_BLUE_SIZE) == 8);
    }

    SECTION("Custom FBConfigOptions control alpha, depth, stencil, double buffering, and MSAA")
    {
        detail::FBConfigOptions options;
        options.colourDepth = 32u;
        options.alphaBits = 8u;
        options.depthBits = 0u;
        options.stencilBits = 0u;
        options.doubleBuffer = false;
        options.samples = 4u;

        auto const attrs = detail::buildFBConfigAttributes(options);
        REQUIRE(attrs.back() == None);
        REQUIRE(detail::normaliseFBConfigAttributes(attrs).has_value());
        REQUIRE(findAttributeValue(attrs, GLX_ALPHA_SIZE) == 8);
        REQUIRE_FALSE(findAttributeValue(attrs, GLX_DEPTH_SIZE).has_value());
        REQUIRE_FALSE(findAttributeValue(attrs, GLX_STENCIL_SIZE).has_value());
        REQUIRE_FALSE(findAttributeValue(attrs, GLX_DOUBLEBUFFER).has_value());
        REQUIRE(findAttributeValue(attrs, GLX_SAMPLE_BUFFERS) == 1);
        REQUIRE(findAttributeValue(attrs, GLX_SAMPLES) == 4);
    }

    SECTION("Sample count of 1 does not enable multisampling")
    {
        detail::FBConfigOptions options;
        options.samples = 1u;

        auto const attrs = detail::buildFBConfigAttributes(options);
        REQUIRE_FALSE(findAttributeValue(attrs, GLX_SAMPLE_BUFFERS).has_value());
        REQUIRE_FALSE(findAttributeValue(attrs, GLX_SAMPLES).has_value());
    }
}

TEST_CASE("Create and operate an XGL RenderWindow", "[morpheus.gfx.gl4.xgl.render_window]")
{
    if (!hasDisplay())
    {
        // LCOV_EXCL_START
        WARN("Skipping live XGL RenderWindow tests because DISPLAY is not set.");
        return;
        // LCOV_EXCL_STOP
    }

    clearCurrentGlxContext();

    SECTION("Creates a hidden window with an attached OpenGL 4 Core context and supports rendering commands")
    {
        auto const config = hiddenWindowConfig("XGL Core Window", 320u, 240u);
        auto windowResult = RenderWindow::create(config);
        INFO("RenderWindow::create error: " << (windowResult.has_value() ? std::string_view{} : std::string_view{windowResult.error()}));
        REQUIRE(windowResult);

        auto& window = windowResult.value();
        RenderWindow const& constWindow = window;
        REQUIRE(window.name() == "XGL Core Window");
        REQUIRE(window.width() == 320u);
        REQUIRE(window.height() == 240u);
        REQUIRE(window.colourDepth() == 32u);
        REQUIRE(window.startX() == 0u);
        REQUIRE(window.startY() == 0u);
        REQUIRE_FALSE(window.fullScreen());
        REQUIRE_FALSE(window.visible());
        (void)window.hasFocus();
        (void)window.refreshRate();
        (void)window.monitor();
        REQUIRE(window.getHandle() != RenderWindow::WindowHandle{});
        REQUIRE(window.getDisplay() != nullptr);
        REQUIRE(window.backingScaleFactor() >= 1.0);
        REQUIRE(window.drawableWidth() == 320u);
        REQUIRE(window.drawableHeight() == 240u);
        REQUIRE(window.context().getGL() != nullptr);
        REQUIRE(constWindow.context().getGL() == window.context().getGL());
        REQUIRE(window.context().getDisplay() == window.getDisplay());
        REQUIRE(window.context().getDrawable() == window.getHandle());
        REQUIRE(window.context().getWindow() == window.getHandle());
        REQUIRE(window.context().getFBConfig() != nullptr);

        auto prevContext = window.makeCurrent();
        INFO("RenderWindow::makeCurrent error: " << (prevContext.has_value() ? std::string_view{} : std::string_view{prevContext.error()}));
        REQUIRE(prevContext);
        REQUIRE(glXGetCurrentContext() == window.context().getGL());
        REQUIRE(glXGetCurrentDrawable() == window.getHandle());

        auto const* const version = gl::glGetString(static_cast<gl::GLenum>(GL_VERSION));
        REQUIRE(version != nullptr);

        gl::GLint majorVersion = 0;
        gl::GLint profileMask = 0;
        gl::glGetIntegerv(static_cast<gl::GLenum>(GL_MAJOR_VERSION), &majorVersion);
        gl::glGetIntegerv(static_cast<gl::GLenum>(GL_CONTEXT_PROFILE_MASK), &profileMask);
        REQUIRE(majorVersion >= 4);
        REQUIRE((static_cast<unsigned int>(profileMask) & static_cast<unsigned int>(GL_CONTEXT_CORE_PROFILE_BIT)) != 0u);

        gl::glClearColor(0.1f, 0.2f, 0.3f, 1.0f);
        gl::glClear(static_cast<gl::ClearBufferMask>(GL_COLOR_BUFFER_BIT));
        REQUIRE(gl::glGetError() == static_cast<gl::GLenum>(GL_NO_ERROR));

        window.swapBuffers();
        window.resize();
        window.show();

        auto* const display = window.getDisplay();
        char const* const extensionsStr = glXQueryExtensionsString(display, DefaultScreen(display));
        std::string_view const extensions = extensionsStr != nullptr ? std::string_view{extensionsStr} : std::string_view{};
        bool const hasExt = detail::hasExtension(extensions, "GLX_EXT_swap_control");
        bool const hasMesa = detail::hasExtension(extensions, "GLX_MESA_swap_control");
        bool const hasSgi = detail::hasExtension(extensions, "GLX_SGI_swap_control");
        bool const isDirect = glXIsDirect(display, window.context().getGL()) == True;

        if (hasExt || (isDirect && hasMesa))
        {
            // LCOV_EXCL_START
            // Requires a GLX driver advertising GLX_EXT_swap_control or GLX_MESA_swap_control (not available under Xvfb).
            auto const enableVsync = window.setVSync(true);
            REQUIRE(enableVsync);
            auto const vsyncEnabled = window.vsync();
            REQUIRE(vsyncEnabled);
            REQUIRE(vsyncEnabled.value());

            auto const disableVsync = window.setVSync(false);
            REQUIRE(disableVsync);
            auto const vsyncDisabled = window.vsync();
            REQUIRE(vsyncDisabled);
            REQUIRE_FALSE(vsyncDisabled.value());
            // LCOV_EXCL_STOP
        }
        else if (hasSgi)
        {
            // LCOV_EXCL_START
            // Requires a GLX driver advertising GLX_SGI_swap_control (not available under Xvfb).
            REQUIRE(window.setVSync(true));
            REQUIRE_FALSE(window.setVSync(false));
            REQUIRE_FALSE(window.vsync());
            // LCOV_EXCL_STOP
        }
        else
        {
            auto const enableVsync = window.setVSync(true);
            REQUIRE_FALSE(enableVsync);
            REQUIRE_FALSE(enableVsync.error().empty());

            auto const disableVsync = window.setVSync(false);
            REQUIRE_FALSE(disableVsync);
            REQUIRE_FALSE(disableVsync.error().empty());

            auto const vsyncState = window.vsync();
            REQUIRE_FALSE(vsyncState);
            REQUIRE_FALSE(vsyncState.error().empty());
        }

        window.clearCurrent();
        REQUIRE(glXGetCurrentContext() == nullptr);
    }

    SECTION("Supports explicit FBConfig attributes and custom context attributes")
    {
        auto const customAttributes = defaultWindowAttributes();
        Context::Attributes const gl40Core{
            .majorVersion = 4,
            .minorVersion = 0,
            .profile = Context::Profile::Core,
            .forwardCompatible = false,
            .debug = false,
        };

        auto windowResult = RenderWindow::create(hiddenWindowConfig("Explicit XGL Window", 256u, 128u), customAttributes, gl40Core);
        INFO("Explicit RenderWindow::create error: " << (windowResult.has_value() ? std::string_view{} : std::string_view{windowResult.error()}));
        REQUIRE(windowResult);
        REQUIRE(windowResult.value().width() == 256u);
        REQUIRE(windowResult.value().height() == 128u);
        REQUIRE(windowResult.value().context().getGL() != nullptr);

        auto prev = windowResult.value().makeCurrent();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentContext() == windowResult.value().context().getGL());
        windowResult.value().clearCurrent();
    }

    SECTION("Owned window selects non-default GLX visual while borrowed window enforces visual compatibility")
    {
        auto displayResult = gfx::x11::makeDisplay();
        REQUIRE(displayResult);
        auto displayPtr = std::move(displayResult).value();
        auto* const rawDisplay = displayPtr.get();
        int const screen = DefaultScreen(rawDisplay);
        ::VisualID const defaultVisualId = XVisualIDFromVisual(DefaultVisual(rawDisplay, screen));

        int numConfigs = 0;
        gfx::x11::XFreePtr<::GLXFBConfig> const configs(glXGetFBConfigs(rawDisplay, screen, &numConfigs));
        REQUIRE(configs);
        REQUIRE(numConfigs > 0);

        std::optional<int> nonDefaultFbConfigId;
        ::VisualID nonDefaultVisualId = 0ul;
        for (int index = 0; index < numConfigs; ++index)
        {
            ::GLXFBConfig candidate = configs.get()[static_cast<std::size_t>(index)];
            int drawableType = 0;
            int renderType = 0;
            int xRenderable = False;
            int fbConfigId = 0;
            bool const isWindowRgba = glXGetFBConfigAttrib(rawDisplay, candidate, GLX_DRAWABLE_TYPE, &drawableType) == Success &&
                                      (static_cast<unsigned int>(drawableType) & static_cast<unsigned int>(GLX_WINDOW_BIT)) != 0u &&
                                      glXGetFBConfigAttrib(rawDisplay, candidate, GLX_RENDER_TYPE, &renderType) == Success &&
                                      (static_cast<unsigned int>(renderType) & static_cast<unsigned int>(GLX_RGBA_BIT)) != 0u &&
                                      glXGetFBConfigAttrib(rawDisplay, candidate, GLX_X_RENDERABLE, &xRenderable) == Success && xRenderable != False &&
                                      glXGetFBConfigAttrib(rawDisplay, candidate, GLX_FBCONFIG_ID, &fbConfigId) == Success;
            if (isWindowRgba)
            {
                gfx::x11::XFreePtr<::XVisualInfo> const visualInfo(glXGetVisualFromFBConfig(rawDisplay, candidate));
                if (visualInfo && visualInfo->visual != nullptr && visualInfo->visualid != defaultVisualId)
                {
                    nonDefaultFbConfigId = fbConfigId;
                    nonDefaultVisualId = visualInfo->visualid;
                    break;
                }
            }
        }

        if (nonDefaultFbConfigId.has_value())
        {
            std::array<Context::PixelFormatAttribute, 3> const nonDefaultAttrs{GLX_FBCONFIG_ID, *nonDefaultFbConfigId, None};

            auto ownedResult = RenderWindow::create(hiddenWindowConfig("Non-Default Visual XGL Window", 160u, 120u), nonDefaultAttrs);
            INFO("Non-default visual RenderWindow::create error: " << (ownedResult.has_value() ? std::string_view{} : std::string_view{ownedResult.error()}));
            REQUIRE(ownedResult);

            auto& owned = ownedResult.value();
            XWindowAttributes ownedAttrs{};
            REQUIRE(XGetWindowAttributes(owned.getDisplay(), owned.getHandle(), &ownedAttrs) != 0);
            REQUIRE(ownedAttrs.visual != nullptr);
            REQUIRE(XVisualIDFromVisual(ownedAttrs.visual) == nonDefaultVisualId);

            auto prev = owned.makeCurrent();
            REQUIRE(prev);
            REQUIRE(glXGetCurrentContext() == owned.context().getGL());
            owned.swapBuffers();
            owned.clearCurrent();

            // Borrowed windows created with the root visual must still reject an incompatible non-default FBConfig.
            ::Window const defaultVisualWindow = XCreateSimpleWindow(
                rawDisplay, RootWindow(rawDisplay, screen), 0, 0, 128u, 96u, 1u, BlackPixel(rawDisplay, screen), WhitePixel(rawDisplay, screen));
            REQUIRE(defaultVisualWindow != None);
            gfx::x11::WindowPtr ownedDefaultWindow(defaultVisualWindow, gfx::x11::detail::XDestroyWindowDispatch(rawDisplay));
            XSync(rawDisplay, False);

            auto const borrowedMismatch = RenderWindow::attach(rawDisplay, defaultVisualWindow, nonDefaultAttrs);
            REQUIRE_FALSE(borrowedMismatch);
            REQUIRE_FALSE(borrowedMismatch.error().empty());
        }
    }

    SECTION("Wraps external X11 windows without taking ownership, supports context sharing and resize")
    {
        auto displayResult = gfx::x11::makeDisplay();
        REQUIRE(displayResult);
        auto displayPtr = std::move(displayResult).value();
        auto* const rawDisplay = displayPtr.get();
        int const screen = DefaultScreen(rawDisplay);

        ::Window const rawWindow1 = XCreateSimpleWindow(
            rawDisplay, RootWindow(rawDisplay, screen), 0, 0, 160u, 120u, 1u, BlackPixel(rawDisplay, screen), WhitePixel(rawDisplay, screen));
        REQUIRE(rawWindow1 != None);
        gfx::x11::WindowPtr ownedWindow1(rawWindow1, gfx::x11::detail::XDestroyWindowDispatch(rawDisplay));
        XStoreName(rawDisplay, rawWindow1, "External X11 Window");

        ::Window const rawWindow2 =
            XCreateSimpleWindow(rawDisplay, RootWindow(rawDisplay, screen), 0, 0, 96u, 64u, 1u, BlackPixel(rawDisplay, screen), WhitePixel(rawDisplay, screen));
        REQUIRE(rawWindow2 != None);
        gfx::x11::WindowPtr ownedWindow2(rawWindow2, gfx::x11::detail::XDestroyWindowDispatch(rawDisplay));
        XSync(rawDisplay, False);

        {
            auto primaryResult = RenderWindow::attach(rawDisplay, rawWindow1);
            INFO("External primary attach error: " << (primaryResult.has_value() ? std::string_view{} : std::string_view{primaryResult.error()}));
            REQUIRE(primaryResult);

            auto& primary = primaryResult.value();
            REQUIRE(primary.getDisplay() == rawDisplay);
            REQUIRE(primary.getHandle() == rawWindow1);
            REQUIRE(primary.name() == "External X11 Window");
            REQUIRE(primary.width() == 160u);
            REQUIRE(primary.height() == 120u);
            REQUIRE(primary.context().getGL() != nullptr);

            auto prev = primary.makeCurrent();
            REQUIRE(prev);
            REQUIRE(glXGetCurrentContext() == primary.context().getGL());
            REQUIRE(glXGetCurrentDrawable() == rawWindow1);

            XResizeWindow(rawDisplay, rawWindow1, 320u, 180u);
            XSync(rawDisplay, False);
            primary.resize();
            REQUIRE(primary.width() == 320u);
            REQUIRE(primary.height() == 180u);
            REQUIRE(primary.drawableWidth() == 320u);
            REQUIRE(primary.drawableHeight() == 180u);

            gl::glClearColor(0.0f, 0.5f, 0.25f, 1.0f);
            gl::glClear(static_cast<gl::ClearBufferMask>(GL_COLOR_BUFFER_BIT));
            REQUIRE(gl::glGetError() == static_cast<gl::GLenum>(GL_NO_ERROR));
            primary.swapBuffers();

            auto const explicitAttrs = defaultWindowAttributes();
            auto sharedResult = RenderWindow::attach(rawDisplay, rawWindow2, explicitAttrs, Context::Attributes{}, primary.context().getGL());
            INFO("External shared attach error: " << (sharedResult.has_value() ? std::string_view{} : std::string_view{sharedResult.error()}));
            REQUIRE(sharedResult);

            auto& shared = sharedResult.value();
            REQUIRE(shared.getDisplay() == rawDisplay);
            REQUIRE(shared.getHandle() == rawWindow2);
            REQUIRE(shared.width() == 96u);
            REQUIRE(shared.height() == 64u);
            REQUIRE(shared.context().getGL() != nullptr);
            REQUIRE(shared.context().getGL() != primary.context().getGL());

            auto prevShared = shared.makeCurrent();
            REQUIRE(prevShared);
            REQUIRE(glXGetCurrentContext() == shared.context().getGL());
            REQUIRE(glXGetCurrentDrawable() == rawWindow2);
            shared.swapBuffers();
            shared.clearCurrent();
            REQUIRE(glXGetCurrentContext() == nullptr);
        }

        // Caller retains ownership of both external X11 windows and the display after RenderWindow teardown.
        XWindowAttributes attrs1{};
        XWindowAttributes attrs2{};
        REQUIRE(XGetWindowAttributes(rawDisplay, rawWindow1, &attrs1) != 0);
        REQUIRE(XGetWindowAttributes(rawDisplay, rawWindow2, &attrs2) != 0);
        REQUIRE(attrs1.width == 320);
        REQUIRE(attrs1.height == 180);
        REQUIRE(attrs2.width == 96);
        REQUIRE(attrs2.height == 64);

        // Wrap external X11 windows by WindowHandle alone (opens an internal owned X11 display connection).
        {
            auto handleOnlyResult = RenderWindow::attach(rawWindow1);
            INFO("External handle-only attach error: " << (handleOnlyResult.has_value() ? std::string_view{} : std::string_view{handleOnlyResult.error()}));
            REQUIRE(handleOnlyResult);

            auto& handleOnly = handleOnlyResult.value();
            REQUIRE(handleOnly.getDisplay() != nullptr);
            REQUIRE(handleOnly.getDisplay() != rawDisplay);
            REQUIRE(handleOnly.getHandle() == rawWindow1);
            REQUIRE(handleOnly.name() == "External X11 Window");
            REQUIRE(handleOnly.width() == 320u);
            REQUIRE(handleOnly.height() == 180u);
            REQUIRE(handleOnly.context().getGL() != nullptr);

            auto prev = handleOnly.makeCurrent();
            REQUIRE(prev);
            REQUIRE(glXGetCurrentContext() == handleOnly.context().getGL());
            handleOnly.swapBuffers();
            handleOnly.clearCurrent();

            auto const explicitAttrs = defaultWindowAttributes();
            auto handleOnlyExplicitResult = RenderWindow::attach(rawWindow2, explicitAttrs);
            INFO("External handle-only explicit attach error: " << (handleOnlyExplicitResult.has_value() ? std::string_view{}
                                                                                                         : std::string_view{handleOnlyExplicitResult.error()}));
            REQUIRE(handleOnlyExplicitResult);
            REQUIRE(handleOnlyExplicitResult.value().getDisplay() != nullptr);
            REQUIRE(handleOnlyExplicitResult.value().getDisplay() != rawDisplay);
            REQUIRE(handleOnlyExplicitResult.value().getHandle() == rawWindow2);
            REQUIRE(handleOnlyExplicitResult.value().context().getGL() != nullptr);
        }

        // External windows must still be alive after single-handle RenderWindow teardown.
        REQUIRE(XGetWindowAttributes(rawDisplay, rawWindow1, &attrs1) != 0);
        REQUIRE(XGetWindowAttributes(rawDisplay, rawWindow2, &attrs2) != 0);
    }

    SECTION("Move construction and move assignment transfer window and context ownership cleanly")
    {
        auto firstResult = RenderWindow::create(hiddenWindowConfig("First XGL Window", 300u, 200u));
        REQUIRE(firstResult);
        auto secondResult = RenderWindow::create(hiddenWindowConfig("Second XGL Window", 400u, 300u));
        REQUIRE(secondResult);

        auto const firstDisplay = firstResult.value().getDisplay();
        auto const firstHandle = firstResult.value().getHandle();
        auto const firstGL = firstResult.value().context().getGL();
        auto const secondDisplay = secondResult.value().getDisplay();
        auto const secondHandle = secondResult.value().getHandle();
        auto const secondGL = secondResult.value().context().getGL();

        RenderWindow moved{std::move(firstResult.value())};
        REQUIRE(moved.getDisplay() == firstDisplay);
        REQUIRE(moved.getHandle() == firstHandle);
        REQUIRE(moved.context().getGL() == firstGL);
        REQUIRE(moved.width() == 300u);
        REQUIRE(moved.height() == 200u);

        // Moved-from window remains in a safe neutral state.
        auto& movedFrom = firstResult.value();
        REQUIRE(movedFrom.getDisplay() == nullptr);
        REQUIRE(movedFrom.getHandle() == RenderWindow::WindowHandle{});
        REQUIRE(movedFrom.context().getGL() == nullptr);
        REQUIRE_FALSE(movedFrom.visible());
        REQUIRE_FALSE(movedFrom.hasFocus());
        REQUIRE(movedFrom.drawableWidth() == 0u);
        REQUIRE(movedFrom.drawableHeight() == 0u);
        movedFrom.show();
        movedFrom.resize();
        movedFrom.swapBuffers();
        movedFrom.clearCurrent();
        REQUIRE_FALSE(movedFrom.setVSync(true));
        REQUIRE_FALSE(movedFrom.vsync());

        // Self-move assignment is a safe no-op.
        auto& selfRef = moved;
        moved = std::move(selfRef);
        REQUIRE(moved.getDisplay() == firstDisplay);
        REQUIRE(moved.getHandle() == firstHandle);
        REQUIRE(moved.context().getGL() == firstGL);

        // Move assignment replaces the previous context before closing the previous X11 window and display.
        moved = std::move(secondResult.value());
        REQUIRE(moved.getDisplay() == secondDisplay);
        REQUIRE(moved.getHandle() == secondHandle);
        REQUIRE(moved.context().getGL() == secondGL);
        REQUIRE(moved.name() == "Second XGL Window");
        REQUIRE(moved.width() == 400u);
        REQUIRE(moved.height() == 300u);
        REQUIRE(secondResult.value().getDisplay() == nullptr);
        REQUIRE(secondResult.value().getHandle() == RenderWindow::WindowHandle{});
        REQUIRE(secondResult.value().context().getGL() == nullptr);

        auto const prev = moved.makeCurrent();
        REQUIRE(prev);
        REQUIRE(glXGetCurrentDisplay() == secondDisplay);
        REQUIRE(glXGetCurrentDrawable() == secondHandle);
        REQUIRE(glXGetCurrentContext() == secondGL);
        moved.clearCurrent();
        REQUIRE(glXGetCurrentContext() == nullptr);
    }

    SECTION("Error paths return descriptive unexpected messages")
    {
        RenderWindow::Config badMonitorConfig = hiddenWindowConfig();
        badMonitorConfig.monitor = Monitor{"NonExistentDisplay999", 0, 0, 0, 0, false};
        auto const badMonitorResult = RenderWindow::create(badMonitorConfig);
        REQUIRE_FALSE(badMonitorResult);
        REQUIRE_FALSE(badMonitorResult.error().empty());

        auto const emptyAttrsResult = RenderWindow::create(hiddenWindowConfig(), std::span<Context::PixelFormatAttribute const>{});
        REQUIRE_FALSE(emptyAttrsResult);
        REQUIRE_FALSE(emptyAttrsResult.error().empty());

        std::array<Context::PixelFormatAttribute, 5> const impossibleAttributes{
            GLX_DRAWABLE_TYPE,
            GLX_WINDOW_BIT,
            GLX_RED_SIZE,
            1024,
            None,
        };
        auto const impossibleAttrsResult = RenderWindow::create(hiddenWindowConfig(), impossibleAttributes);
        REQUIRE_FALSE(impossibleAttrsResult);
        REQUIRE_FALSE(impossibleAttrsResult.error().empty());

        auto const unsupportedVersionResult = RenderWindow::create(hiddenWindowConfig(), Context::Attributes{.majorVersion = 99, .minorVersion = 0});
        REQUIRE_FALSE(unsupportedVersionResult);
        REQUIRE_FALSE(unsupportedVersionResult.error().empty());

        auto const nullDisplayDefault = RenderWindow::attach(static_cast<RenderWindow::DisplayHandle>(nullptr), RenderWindow::WindowHandle{1ul});
        REQUIRE_FALSE(nullDisplayDefault);
        REQUIRE_FALSE(nullDisplayDefault.error().empty());

        auto const attrs = defaultWindowAttributes();
        auto const nullDisplayExplicit = RenderWindow::attach(static_cast<RenderWindow::DisplayHandle>(nullptr), RenderWindow::WindowHandle{1ul}, attrs);
        REQUIRE_FALSE(nullDisplayExplicit);
        REQUIRE_FALSE(nullDisplayExplicit.error().empty());

        auto hostWindow = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Error Host"));
        REQUIRE(hostWindow);
        auto* const display = hostWindow.value().getDisplay();

        auto const zeroHandleDefault = RenderWindow::attach(display, RenderWindow::WindowHandle{});
        REQUIRE_FALSE(zeroHandleDefault);
        REQUIRE_FALSE(zeroHandleDefault.error().empty());

        auto const zeroHandleExplicit = RenderWindow::attach(display, RenderWindow::WindowHandle{}, attrs);
        REQUIRE_FALSE(zeroHandleExplicit);
        REQUIRE_FALSE(zeroHandleExplicit.error().empty());

        auto const bogusHandleDefault = RenderWindow::attach(display, RenderWindow::WindowHandle{0x7FFFFFFFul});
        REQUIRE_FALSE(bogusHandleDefault);
        REQUIRE_FALSE(bogusHandleDefault.error().empty());

        auto const bogusHandleExplicit = RenderWindow::attach(display, RenderWindow::WindowHandle{0x7FFFFFFFul}, attrs);
        REQUIRE_FALSE(bogusHandleExplicit);
        REQUIRE_FALSE(bogusHandleExplicit.error().empty());

        // Empty-brace argument selects the Config overload cleanly.
        auto const defaultConfigResult = RenderWindow::create({});
        REQUIRE(defaultConfigResult);
        REQUIRE(defaultConfigResult->getHandle() != RenderWindow::WindowHandle{});

        auto const handleOnlyZeroDefault = RenderWindow::attach(RenderWindow::WindowHandle{});
        REQUIRE_FALSE(handleOnlyZeroDefault);
        REQUIRE_FALSE(handleOnlyZeroDefault.error().empty());

        auto const handleOnlyZeroExplicit = RenderWindow::attach(RenderWindow::WindowHandle{}, attrs);
        REQUIRE_FALSE(handleOnlyZeroExplicit);
        REQUIRE_FALSE(handleOnlyZeroExplicit.error().empty());

        auto const handleOnlyBogusDefault = RenderWindow::attach(RenderWindow::WindowHandle{0x7FFFFFFFul});
        REQUIRE_FALSE(handleOnlyBogusDefault);
        REQUIRE_FALSE(handleOnlyBogusDefault.error().empty());

        auto const handleOnlyBogusExplicit = RenderWindow::attach(RenderWindow::WindowHandle{0x7FFFFFFFul}, attrs);
        REQUIRE_FALSE(handleOnlyBogusExplicit);
        REQUIRE_FALSE(handleOnlyBogusExplicit.error().empty());
    }
}

TEST_CASE("XGL RenderWindow handles WindowLoop close and destroy events", "[morpheus.gfx.gl4.xgl.render_window.close]")
{
    if (!hasDisplay())
    {
        SKIP("X11 DISPLAY is unavailable"); // LCOV_EXCL_LINE
    }

    auto const queueDeleteMessage = [](::Display* const display, ::Window const window)
    {
        Atom const wmProtocols = XInternAtom(display, "WM_PROTOCOLS", False);
        Atom const wmDeleteWindow = XInternAtom(display, "WM_DELETE_WINDOW", False);
        REQUIRE(wmProtocols != None);
        REQUIRE(wmDeleteWindow != None);

        XEvent closeEvent{};
        closeEvent.type = ClientMessage;
        closeEvent.xclient.display = display;
        closeEvent.xclient.window = window;
        closeEvent.xclient.message_type = wmProtocols;
        closeEvent.xclient.format = 32;
        closeEvent.xclient.data.l[0] = static_cast<long>(wmDeleteWindow);
        XPutBackEvent(display, &closeEvent);
    };

    SECTION("Owned window WM_DELETE_WINDOW closes the window and detaches the GLX drawable")
    {
        auto windowResult = RenderWindow::create(hiddenWindowConfig("XGL Close Owned"));
        REQUIRE(windowResult);
        auto& window = windowResult.value();

        gfx::WindowLoop loop;
        REQUIRE(loop.addWindow(window));
        queueDeleteMessage(window.getDisplay(), window.getHandle());
        loop.run();

        REQUIRE(loop.empty());
        REQUIRE(window.getHandle() == RenderWindow::WindowHandle{});
        REQUIRE(window.context().getDrawable() == 0ul);
        REQUIRE_FALSE(window.context().getWindow().has_value());

        // Swapping buffers after close must be a safe no-op rather than passing a destroyed XID to GLX.
        window.swapBuffers();
    }

    SECTION("Externally attached window preserves its borrowed drawable on close and destroy notifications")
    {
        auto hostResult = gfx::x11::RenderWindow::create(hiddenWindowConfig("XGL Close Host"));
        REQUIRE(hostResult);
        auto& host = hostResult.value();
        XSync(host.getDisplay(), False);

        auto attachedResult = RenderWindow::attach(host.getDisplay(), host.getHandle());
        REQUIRE(attachedResult);
        auto& attached = attachedResult.value();

        gfx::WindowLoop loop;
        REQUIRE(loop.addWindow(attached));
        queueDeleteMessage(host.getDisplay(), host.getHandle());
        loop.run();

        REQUIRE(loop.empty());
        REQUIRE(attached.getHandle() == host.getHandle());
        REQUIRE(attached.context().getDrawable() == host.getHandle());

        attached.onNativeWindowDestroyed();
        REQUIRE(attached.getHandle() == host.getHandle());
        REQUIRE(attached.context().getDrawable() == host.getHandle());
    }

    SECTION("Owned window external destruction detaches the GLX drawable via DestroyNotify")
    {
        auto windowResult = RenderWindow::create(hiddenWindowConfig("XGL Destroy Owned"));
        REQUIRE(windowResult);
        auto& window = windowResult.value();

        gfx::WindowLoop loop;
        REQUIRE(loop.addWindow(window));

        XDestroyWindow(window.getDisplay(), window.getHandle());
        XSync(window.getDisplay(), False);

        loop.run();
        REQUIRE(loop.empty());
        REQUIRE(window.getHandle() == RenderWindow::WindowHandle{});
        REQUIRE(window.context().getDrawable() == 0ul);
        REQUIRE_FALSE(window.context().getWindow().has_value());
        window.swapBuffers();
    }
}

} // namespace morpheus::gfx::gl4::xgl
