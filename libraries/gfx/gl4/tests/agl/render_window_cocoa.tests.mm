#include <morpheus/gfx/gl4/agl/render_window.hpp>

#import <Cocoa/Cocoa.h>

#include <catch2/catch_all.hpp>

#include <array>

namespace morpheus::gfx::gl4::agl
{

namespace
{

constexpr auto defaultTestAttributes() -> std::array<Context::PixelFormatAttribute, 12>
{
    return {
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
}

} // namespace

TEST_CASE("Create an AGL RenderWindow attached to external Cocoa handles", "[morpheus.gfx.gl4.agl.render_window.cocoa]")
{
    SECTION("Wraps an external NSWindow without taking ownership and updates on resize")
    {
        @autoreleasepool
        {
            [NSApplication sharedApplication];
            NSWindow* const cocoaWindow = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 160, 120)
                                                                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskResizable
                                                                        backing:NSBackingStoreBuffered
                                                                          defer:NO];
            REQUIRE(cocoaWindow != nil);
            [cocoaWindow setReleasedWhenClosed:NO];
            [cocoaWindow setTitle:@"External Cocoa Window"];

            {
                auto windowResult = RenderWindow::create(static_cast<RenderWindow::WindowHandle>(cocoaWindow));
                REQUIRE(windowResult);

                auto& renderWindow = windowResult.value();
                REQUIRE(renderWindow.getHandle() == static_cast<RenderWindow::WindowHandle>(cocoaWindow));
                REQUIRE(renderWindow.name() == "External Cocoa Window");
                REQUIRE(renderWindow.width() == 160u);
                REQUIRE(renderWindow.height() == 120u);
                REQUIRE(renderWindow.context().getGL() != nullptr);
                REQUIRE(renderWindow.context().getNativeContext() != nullptr);

                auto prev = renderWindow.makeCurrent();
                REQUIRE(prev);
                REQUIRE(CGLGetCurrentContext() == renderWindow.context().getGL());
                REQUIRE([NSOpenGLContext currentContext] == static_cast<NSOpenGLContext*>(renderWindow.context().getNativeContext()));

                [cocoaWindow setContentSize:NSMakeSize(320, 180)];
                renderWindow.resize();
                REQUIRE(renderWindow.width() == 320u);
                REQUIRE(renderWindow.height() == 180u);

                gl::glClearColor(0.0f, 0.5f, 0.25f, 1.0f);
                gl::glClear(static_cast<gl::ClearBufferMask>(GL_COLOR_BUFFER_BIT));
                REQUIRE(gl::glGetError() == static_cast<gl::GLenum>(GL_NO_ERROR));
                renderWindow.swapBuffers();

                renderWindow.clearCurrent();
                REQUIRE(CGLGetCurrentContext() == nullptr);
            }

            // Caller still owns the external NSWindow after RenderWindow is destroyed
            REQUIRE([cocoaWindow contentView] != nil);
            [cocoaWindow close];
            [cocoaWindow release];
        }
    }

    SECTION("Wraps an external NSView using explicit pixel format attributes")
    {
        @autoreleasepool
        {
            NSView* const view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 96, 64)];
            REQUIRE(view != nil);

            {
                auto const attributes = defaultTestAttributes();
                auto windowResult = RenderWindow::create(static_cast<RenderWindow::WindowHandle>(view), attributes);
                REQUIRE(windowResult);

                auto& renderWindow = windowResult.value();
                REQUIRE(renderWindow.getHandle() == static_cast<RenderWindow::WindowHandle>(view));
                REQUIRE(renderWindow.width() == 96u);
                REQUIRE(renderWindow.height() == 64u);
                REQUIRE(renderWindow.visible());
                REQUIRE_FALSE(renderWindow.hasFocus());
                REQUIRE(renderWindow.context().getNativeContext() != nullptr);

                auto prev = renderWindow.makeCurrent();
                REQUIRE(prev);
                [view setFrameSize:NSMakeSize(128, 80)];
                renderWindow.resize();
                REQUIRE(renderWindow.width() == 128u);
                REQUIRE(renderWindow.height() == 80u);
                renderWindow.swapBuffers();
                renderWindow.clearCurrent();
            }

            [view release];
        }
    }

    SECTION("Rejects non-NSWindow/NSView Objective-C object handles")
    {
        @autoreleasepool
        {
            NSObject* const notAWindow = [[NSObject alloc] init];
            auto const result = RenderWindow::create(static_cast<RenderWindow::WindowHandle>(notAWindow));
            REQUIRE_FALSE(result);
            REQUIRE_FALSE(result.error().empty());

            auto const attrsResult = RenderWindow::create(static_cast<RenderWindow::WindowHandle>(notAWindow), defaultTestAttributes());
            REQUIRE_FALSE(attrsResult);
            REQUIRE_FALSE(attrsResult.error().empty());

            [notAWindow release];
        }
    }
}

TEST_CASE("AGL Context flushBuffer, update, and swap interval operations", "[morpheus.gfx.gl4.agl.context.swap]")
{
    auto const attributes = defaultTestAttributes();

    SECTION("Headless context supports swap interval, flushBuffer, and update")
    {
        auto context = Context::create(attributes);
        REQUIRE(context);

        REQUIRE(context.value().setSwapInterval(1));
        auto const enabled = context.value().swapInterval();
        REQUIRE(enabled);
        REQUIRE(enabled.value() == 1);

        REQUIRE(context.value().setSwapInterval(0));
        auto const disabled = context.value().swapInterval();
        REQUIRE(disabled);
        REQUIRE(disabled.value() == 0);

        context.value().update();
        context.value().flushBuffer();
    }

    SECTION("Uninitialised context returns error on swap interval operations and safely no-ops flush/update")
    {
        CGLSetCurrentContext(nullptr);
        Context emptyContext{};
        REQUIRE(emptyContext.getGL() == nullptr);
        REQUIRE_FALSE(emptyContext.setSwapInterval(1));
        REQUIRE_FALSE(emptyContext.swapInterval());
        emptyContext.update();
        emptyContext.flushBuffer();
    }
}

} // namespace morpheus::gfx::gl4::agl
