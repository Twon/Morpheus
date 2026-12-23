#include <morpheus/gfx/gl4/agl/detail/render_window.hpp>
#include <morpheus/gfx/gl4/agl/render_window.hpp>
#include <morpheus/gfx/gl4/render_system.hpp>
#include <morpheus/gfx/gl4/traits.hpp>
#include <morpheus/gfx/platform/concepts/render_window.hpp>

#include <catch2/catch_all.hpp>

#include <algorithm>
#include <array>
#include <concepts>
#include <future>
#include <span>
#include <type_traits>
#include <utility>

namespace morpheus::gfx::gl4::agl
{

namespace
{

[[nodiscard]] auto hasAttribute(std::span<Context::PixelFormatAttribute const> const attributes, Context::PixelFormatAttribute const key) -> bool
{
    return std::ranges::find(attributes, key) != attributes.end();
}

[[nodiscard]] auto findAttributeValue(std::span<Context::PixelFormatAttribute const> const attributes, Context::PixelFormatAttribute const key)
    -> std::optional<Context::PixelFormatAttribute>
{
    for (std::size_t i = 0; i + 1u < attributes.size(); ++i)
    {
        if (attributes[i] == key)
        {
            return attributes[i + 1u];
        }
    }
    return std::nullopt;
}

[[nodiscard]] auto hiddenWindowConfig(std::string title = "AGL Test Window", std::uint16_t const width = 320u, std::uint16_t const height = 240u)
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

} // namespace

TEST_CASE("AGL RenderWindow satisfies concepts and type traits", "[morpheus.gfx.gl4.agl.render_window.traits]")
{
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderWindow>);
    STATIC_REQUIRE(gfx::concepts::RenderWindow<gfx::macos::RenderWindow>);
    STATIC_REQUIRE(std::same_as<gl4::GL4Traits::RenderWindow, RenderWindow>);
    STATIC_REQUIRE(std::same_as<gl4::RenderSystem<gl4::GL4Traits>::RenderWindow, RenderWindow>);
    STATIC_REQUIRE(std::same_as<gl4::RenderSystem<gl4::GL4Traits>::Window, RenderWindow>);

    STATIC_REQUIRE_FALSE(std::copy_constructible<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<RenderWindow&&, RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<gfx::macos::RenderWindow&&, gfx::macos::RenderWindow>);
}

TEST_CASE("AGL pixel format attribute builder maps WindowConfig and PixelFormatOptions", "[morpheus.gfx.gl4.agl.render_window.pixel_format]")
{
    SECTION("Default WindowConfig builds a 32-bit double-buffered OpenGL 4 Core attribute list")
    {
        gfx::WindowConfig const config;
        auto const attrs = detail::buildPixelFormatAttributes(config);

        REQUIRE_FALSE(attrs.empty());
        REQUIRE(attrs.back() == 0);
        REQUIRE(findAttributeValue(attrs, kCGLPFAOpenGLProfile) == kCGLOGLPVersion_GL4_Core);
        REQUIRE(findAttributeValue(attrs, kCGLPFAColorSize) == 24);
        REQUIRE(findAttributeValue(attrs, kCGLPFAAlphaSize) == 8);
        REQUIRE(findAttributeValue(attrs, kCGLPFADepthSize) == 24);
        REQUIRE(findAttributeValue(attrs, kCGLPFAStencilSize) == 8);
        REQUIRE(hasAttribute(attrs, kCGLPFADoubleBuffer));
        REQUIRE_FALSE(hasAttribute(attrs, kCGLPFAMultisample));
        REQUIRE_FALSE(hasAttribute(attrs, kCGLPFARendererID));
    }

    SECTION("24-bit, 16-bit, and 0-bit colour depths map appropriately without alpha requirement")
    {
        gfx::WindowConfig config24;
        config24.colourDepth = 24u;
        auto const attrs24 = detail::buildPixelFormatAttributes(config24);
        REQUIRE(findAttributeValue(attrs24, kCGLPFAColorSize) == 24);
        REQUIRE_FALSE(hasAttribute(attrs24, kCGLPFAAlphaSize));

        gfx::WindowConfig config16;
        config16.colourDepth = 16u;
        auto const attrs16 = detail::buildPixelFormatAttributes(config16);
        REQUIRE(findAttributeValue(attrs16, kCGLPFAColorSize) == 16);
        REQUIRE_FALSE(hasAttribute(attrs16, kCGLPFAAlphaSize));

        gfx::WindowConfig config0;
        config0.colourDepth = 0u;
        auto const attrs0 = detail::buildPixelFormatAttributes(config0);
        REQUIRE(findAttributeValue(attrs0, kCGLPFAColorSize) == 24);
        REQUIRE_FALSE(hasAttribute(attrs0, kCGLPFAAlphaSize));
    }

    SECTION("Custom PixelFormatOptions control depth, stencil, double buffering, MSAA, and renderer ID")
    {
        detail::PixelFormatOptions options;
        options.colourDepth = 32u;
        options.depthBits = 0u;
        options.stencilBits = 0u;
        options.doubleBuffer = false;
        options.samples = 4u;
        options.rendererId = 0x00020400u;

        auto const attrs = detail::buildPixelFormatAttributes(options);
        REQUIRE(attrs.back() == 0);
        REQUIRE_FALSE(hasAttribute(attrs, kCGLPFADepthSize));
        REQUIRE_FALSE(hasAttribute(attrs, kCGLPFAStencilSize));
        REQUIRE_FALSE(hasAttribute(attrs, kCGLPFADoubleBuffer));
        REQUIRE(hasAttribute(attrs, kCGLPFAMultisample));
        REQUIRE(findAttributeValue(attrs, kCGLPFASampleBuffers) == 1);
        REQUIRE(findAttributeValue(attrs, kCGLPFASamples) == 4);
        REQUIRE(findAttributeValue(attrs, kCGLPFARendererID) == static_cast<Context::PixelFormatAttribute>(0x00020400u));
    }

    SECTION("Sample count of 1 does not enable multisampling")
    {
        detail::PixelFormatOptions options;
        options.samples = 1u;

        auto const attrs = detail::buildPixelFormatAttributes(options);
        REQUIRE_FALSE(hasAttribute(attrs, kCGLPFAMultisample));
        REQUIRE_FALSE(hasAttribute(attrs, kCGLPFASamples));
    }
}

TEST_CASE("Create and operate an AGL RenderWindow", "[morpheus.gfx.gl4.agl.render_window]")
{
    SECTION("Creates a hidden window with an attached OpenGL 4 Core context and supports rendering commands")
    {
        auto const config = hiddenWindowConfig("AGL Core Window", 320u, 240u);
        auto windowResult = RenderWindow::create(config);
        REQUIRE(windowResult);

        auto& window = windowResult.value();
        REQUIRE(window.name() == "AGL Core Window");
        REQUIRE(window.width() == 320u);
        REQUIRE(window.height() == 240u);
        REQUIRE(window.colourDepth() == 32u);
        REQUIRE_FALSE(window.fullScreen());
        REQUIRE_FALSE(window.visible());
        REQUIRE(window.getHandle() != nullptr);
        REQUIRE(window.backingScaleFactor() >= 1.0);
        REQUIRE(window.drawableWidth() >= window.width());
        REQUIRE(window.drawableHeight() >= window.height());
        REQUIRE(window.context().getGL() != nullptr);
        REQUIRE(window.context().getPixelFormat() != nullptr);
        REQUIRE(window.context().getNativeContext() != nullptr);

        auto prevContext = window.makeCurrent();
        REQUIRE(prevContext);
        REQUIRE(CGLGetCurrentContext() == window.context().getGL());

        auto const* const version = gl::glGetString(static_cast<gl::GLenum>(GL_VERSION));
        REQUIRE(version != nullptr);

        gl::glClearColor(0.1f, 0.2f, 0.3f, 1.0f);
        gl::glClear(static_cast<gl::ClearBufferMask>(GL_COLOR_BUFFER_BIT));
        REQUIRE(gl::glGetError() == static_cast<gl::GLenum>(GL_NO_ERROR));

        window.swapBuffers();
        window.resize();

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

        window.clearCurrent();
        REQUIRE(CGLGetCurrentContext() == nullptr);
    }

    SECTION("Supports context sharing and explicit pixel format attributes")
    {
        auto first = RenderWindow::create(hiddenWindowConfig("Primary AGL Window", 200u, 150u));
        REQUIRE(first);

        std::array<Context::PixelFormatAttribute, 12> const customAttributes{
            kCGLPFAOpenGLProfile,
            kCGLOGLPVersion_GL4_Core,
            kCGLPFAColorSize,
            24,
            kCGLPFAAlphaSize,
            8,
            kCGLPFADepthSize,
            24,
            kCGLPFAStencilSize,
            8,
            kCGLPFADoubleBuffer,
            0,
        };

        auto shared = RenderWindow::create(hiddenWindowConfig("Shared AGL Window", 256u, 128u), customAttributes, first.value().context().getGL());
        REQUIRE(shared);
        REQUIRE(shared.value().width() == 256u);
        REQUIRE(shared.value().height() == 128u);
        REQUIRE(shared.value().context().getGL() != nullptr);
        REQUIRE(shared.value().context().getGL() != first.value().context().getGL());
    }

    SECTION("Move construction and move assignment transfer window and context ownership cleanly")
    {
        auto firstResult = RenderWindow::create(hiddenWindowConfig("First Window", 300u, 200u));
        REQUIRE(firstResult);
        auto secondResult = RenderWindow::create(hiddenWindowConfig("Second Window", 400u, 300u));
        REQUIRE(secondResult);

        auto const firstHandle = firstResult.value().getHandle();
        auto const firstGL = firstResult.value().context().getGL();
        auto const secondHandle = secondResult.value().getHandle();
        auto const secondGL = secondResult.value().context().getGL();

        RenderWindow moved{std::move(firstResult.value())};
        REQUIRE(moved.getHandle() == firstHandle);
        REQUIRE(moved.context().getGL() == firstGL);
        REQUIRE(moved.width() == 300u);
        REQUIRE(moved.height() == 200u);
        REQUIRE(firstResult.value().getHandle() == nullptr);
        REQUIRE(firstResult.value().context().getGL() == nullptr);

        // Self-move assignment is a safe no-op
        auto& selfRef = moved;
        moved = std::move(selfRef);
        REQUIRE(moved.getHandle() == firstHandle);
        REQUIRE(moved.context().getGL() == firstGL);

        // Move assignment replaces the previous context before closing the previous window
        moved = std::move(secondResult.value());
        REQUIRE(moved.getHandle() == secondHandle);
        REQUIRE(moved.context().getGL() == secondGL);
        REQUIRE(moved.name() == "Second Window");
        REQUIRE(moved.width() == 400u);
        REQUIRE(moved.height() == 300u);
        REQUIRE(secondResult.value().getHandle() == nullptr);
        REQUIRE(secondResult.value().context().getGL() == nullptr);

        auto const prev = moved.makeCurrent();
        REQUIRE(prev);
        REQUIRE(CGLGetCurrentContext() == secondGL);
        moved.clearCurrent();

        // Closing an owned window detaches the Cocoa drawable and clears the window handle.
        moved.close();
        REQUIRE(moved.getHandle() == nullptr);
        REQUIRE(moved.context().getNativeContext() == nullptr);
        moved.swapBuffers();
        moved.close();
        REQUIRE(moved.getHandle() == nullptr);
    }

    SECTION("Closing an externally attached window preserves the borrowed handle and drawable")
    {
        auto hostResult = gfx::macos::RenderWindow::create(hiddenWindowConfig("AGL Close Host", 240u, 160u));
        REQUIRE(hostResult);
        auto& host = hostResult.value();

        auto attachedResult = RenderWindow::attach(host.getHandle());
        REQUIRE(attachedResult);
        auto& attached = attachedResult.value();

        auto const hostHandle = host.getHandle();
        auto const nativeContext = attached.context().getNativeContext();
        REQUIRE(nativeContext != nullptr);

        attached.close();
        REQUIRE(attached.getHandle() == hostHandle);
        REQUIRE(attached.context().getNativeContext() == nativeContext);
    }

    SECTION("Error paths return descriptive unexpected messages")
    {
        RenderWindow::Config badMonitorConfig = hiddenWindowConfig();
        badMonitorConfig.monitor = Monitor{"NonExistentDisplay999", 0, 0, 1920, 1080, false};
        auto badMonitorResult = RenderWindow::create(badMonitorConfig);
        REQUIRE_FALSE(badMonitorResult);
        REQUIRE_FALSE(badMonitorResult.error().empty());

        std::array<Context::PixelFormatAttribute, 2> const invalidAttributes{999999, 0};
        auto badAttrsResult = RenderWindow::create(hiddenWindowConfig(), invalidAttributes);
        REQUIRE_FALSE(badAttrsResult);
        REQUIRE_FALSE(badAttrsResult.error().empty());

        auto nullHandleResult = RenderWindow::attach(static_cast<RenderWindow::WindowHandle>(nullptr));
        REQUIRE_FALSE(nullHandleResult);
        REQUIRE_FALSE(nullHandleResult.error().empty());

        auto workerResult = std::async(std::launch::async, [] { return RenderWindow::create(hiddenWindowConfig()); }).get();
        REQUIRE_FALSE(workerResult);
        REQUIRE(workerResult.error().find("worker thread") != std::string::npos);
    }
}

} // namespace morpheus::gfx::gl4::agl
