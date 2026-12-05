#include <morpheus/gfx/platform/concepts/render_window.hpp>
#include <morpheus/gfx/platform/macos/render_window.hpp>

#import <Cocoa/Cocoa.h>

#include <catch2/catch_all.hpp>

#include <future>
#include <utility>

namespace morpheus::gfx::macos
{

TEST_CASE("Create, resize, and move a macOS platform RenderWindow", "[morpheus.gfx.macos.render_window]")
{
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderWindow>);

    SECTION("Creates a hidden window without blocking and transfers ownership on move")
    {
        RenderWindow::Config config;
        config.windowName = "macOS Platform Window";
        config.width = 320u;
        config.height = 200u;
        config.colourDepth = 32u;
        config.visible = false;
        config.fullScreen = false;

        auto result = RenderWindow::create(config);
        REQUIRE(result);

        auto window = std::move(result.value());
        auto const originalHandle = window.getHandle();
        REQUIRE(originalHandle != nullptr);
        REQUIRE(window.name() == "macOS Platform Window");
        REQUIRE(window.width() == 320u);
        REQUIRE(window.height() == 200u);
        REQUIRE(window.colourDepth() == 32u);
        REQUIRE_FALSE(window.fullScreen());
        REQUIRE_FALSE(window.visible());

        RenderWindow moved{std::move(window)};
        REQUIRE(moved.getHandle() == originalHandle);
        REQUIRE(window.getHandle() == nullptr);
        REQUIRE_FALSE(window.visible());
        REQUIRE_FALSE(window.hasFocus());
        window.show();
        window.resize();

        @autoreleasepool
        {
            [static_cast<NSWindow*>(moved.getHandle()) setContentSize:NSMakeSize(480, 270)];
        }
        moved.resize();
        REQUIRE(moved.width() == 480u);
        REQUIRE(moved.height() == 270u);
    }

    SECTION("Wraps external NSWindow and NSView handles safely")
    {
        @autoreleasepool
        {
            [NSApplication sharedApplication];
            NSWindow* const nsWindow = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 140, 90)
                                                                   styleMask:NSWindowStyleMaskTitled
                                                                     backing:NSBackingStoreBuffered
                                                                       defer:NO];
            REQUIRE(nsWindow != nil);
            [nsWindow setReleasedWhenClosed:NO];
            [nsWindow setTitle:@"Wrapped NSWindow"];

            {
                auto wrapped = RenderWindow::create(static_cast<RenderWindow::WindowHandle>(nsWindow));
                REQUIRE(wrapped);
                REQUIRE(wrapped.value().name() == "Wrapped NSWindow");
                REQUIRE(wrapped.value().width() == 140u);
                REQUIRE(wrapped.value().height() == 90u);
                REQUIRE(wrapped.value().getHandle() == static_cast<RenderWindow::WindowHandle>(nsWindow));
            }

            [nsWindow close];
            [nsWindow release];

            NSView* const nsView = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 80, 60)];
            REQUIRE(nsView != nil);
            {
                auto wrappedView = RenderWindow::create(static_cast<RenderWindow::WindowHandle>(nsView));
                REQUIRE(wrappedView);
                REQUIRE(wrappedView.value().width() == 80u);
                REQUIRE(wrappedView.value().height() == 60u);
                REQUIRE(wrappedView.value().visible());
                REQUIRE_FALSE(wrappedView.value().hasFocus());
            }
            [nsView release];
        }
    }

    SECTION("Rejects invalid handles, missing monitors, and worker-thread creation")
    {
        auto nullResult = RenderWindow::create(static_cast<RenderWindow::WindowHandle>(nullptr));
        REQUIRE_FALSE(nullResult);

        @autoreleasepool
        {
            NSObject* const obj = [[NSObject alloc] init];
            auto invalidObjResult = RenderWindow::create(static_cast<RenderWindow::WindowHandle>(obj));
            REQUIRE_FALSE(invalidObjResult);
            [obj release];
        }

        RenderWindow::Config badMonitorConfig;
        badMonitorConfig.visible = false;
        badMonitorConfig.monitor = Monitor{"MissingDisplay123", 0, 0, 800, 600, false};
        auto missingMonitorResult = RenderWindow::create(badMonitorConfig);
        REQUIRE_FALSE(missingMonitorResult);

        auto workerResult = std::async(std::launch::async, [] {
                                RenderWindow::Config cfg;
                                cfg.visible = false;
                                return RenderWindow::create(cfg);
                            }).get();
        REQUIRE_FALSE(workerResult);
    }
}

} // namespace morpheus::gfx::macos
