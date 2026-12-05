#include <morpheus/gfx/gl4/agl/context.hpp>

#import <Cocoa/Cocoa.h>

#include <catch2/catch_all.hpp>

#include <array>

namespace morpheus::gfx::gl4::agl
{

namespace
{

constexpr auto defaultWindowAttributes() -> std::array<CGLPixelFormatAttribute, 12>
{
    return {
        kCGLPFAOpenGLProfile,
        static_cast<CGLPixelFormatAttribute>(kCGLOGLPVersion_GL4_Core),
        kCGLPFAColorSize,
        static_cast<CGLPixelFormatAttribute>(24),
        kCGLPFAAlphaSize,
        static_cast<CGLPixelFormatAttribute>(8),
        kCGLPFADepthSize,
        static_cast<CGLPixelFormatAttribute>(24),
        kCGLPFAStencilSize,
        static_cast<CGLPixelFormatAttribute>(8),
        kCGLPFADoubleBuffer,
        static_cast<CGLPixelFormatAttribute>(0),
    };
}

} // namespace

TEST_CASE("Create an AGL Context attached to Cocoa objects", "[morpheus.gfx.gl4.agl.context.window]")
{
    auto const attributes = defaultWindowAttributes();

    SECTION("Attaches to an NSView handle and synchronises NSOpenGLContext current state")
    {
        @autoreleasepool
        {
            NSView* const view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 64, 64)];
            REQUIRE(view != nil);

            {
                auto context = Context::create(static_cast<Context::WindowHandle>(view), attributes);
                REQUIRE(context);
                REQUIRE(context.value().getGL() != nullptr);
                REQUIRE(context.value().getPixelFormat() != nullptr);
                REQUIRE(context.value().getNativeContext() != nullptr);

                [NSOpenGLContext clearCurrentContext];
                CGLSetCurrentContext(nullptr);

                auto prev = context.value().enable();
                REQUIRE(prev);
                REQUIRE(CGLGetCurrentContext() == context.value().getGL());
                REQUIRE([NSOpenGLContext currentContext] == static_cast<NSOpenGLContext*>(context.value().getNativeContext()));
                REQUIRE(prev.value().getGL() == nullptr);
                REQUIRE(prev.value().getNativeContext() == nullptr);

                context.value().disable();
                REQUIRE(CGLGetCurrentContext() == nullptr);
                REQUIRE([NSOpenGLContext currentContext] == nil);

                auto reEnabled = context.value().enable();
                REQUIRE(reEnabled);
                auto restored = prev.value().enable();
                REQUIRE(restored);
                REQUIRE(restored.value().getNativeContext() == context.value().getNativeContext());
                REQUIRE(CGLGetCurrentContext() == nullptr);
                REQUIRE([NSOpenGLContext currentContext] == nil);
            }

            [view release];
        }
    }

    SECTION("Rejects non-NSWindow/NSView Objective-C object handles")
    {
        @autoreleasepool
        {
            NSObject* const notAWindow = [[NSObject alloc] init];
            auto result = Context::create(static_cast<Context::WindowHandle>(notAWindow), attributes);
            REQUIRE_FALSE(result);
            REQUIRE_FALSE(result.error().empty());
            [notAWindow release];
        }
    }

    SECTION("Attaches to an NSWindow handle via its contentView")
    {
        @autoreleasepool
        {
            [NSApplication sharedApplication];
            NSWindow* const window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 64, 64)
                                                                 styleMask:NSWindowStyleMaskBorderless
                                                                   backing:NSBackingStoreBuffered
                                                                     defer:YES];
            REQUIRE(window != nil);
            [window setReleasedWhenClosed:NO];

            {
                auto context = Context::create(static_cast<Context::WindowHandle>(window), attributes);
                REQUIRE(context);
                REQUIRE(context.value().getGL() != nullptr);
                REQUIRE(context.value().getNativeContext() != nullptr);

                auto prev = context.value().enable();
                REQUIRE(prev);
                REQUIRE(CGLGetCurrentContext() == context.value().getGL());
                REQUIRE([NSOpenGLContext currentContext] == static_cast<NSOpenGLContext*>(context.value().getNativeContext()));

                context.value().disable();
                REQUIRE(CGLGetCurrentContext() == nullptr);
                REQUIRE([NSOpenGLContext currentContext] == nil);
            }

            [window close];
            [window release];
        }
    }
}

} // namespace morpheus::gfx::gl4::agl
