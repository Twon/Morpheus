#include <morpheus/gfx/platform/concepts/render_window.hpp>
#include <morpheus/gfx/platform/macos/render_window.hpp>
#include <morpheus/gfx/platform/window_loop.hpp>

#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>

#include <catch2/catch_all.hpp>

#include <cmath>
#include <future>
#include <type_traits>
#include <utility>

namespace morpheus::gfx::macos
{

TEST_CASE("Create, resize, and move a macOS platform RenderWindow", "[morpheus.gfx.macos.render_window]")
{
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<RenderWindow&&, RenderWindow>);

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

        RenderWindow window(std::move(result.value()));
        auto const originalHandle = window.getHandle();
        REQUIRE(originalHandle != nullptr);
        REQUIRE(window.getViewHandle() != nullptr);
        REQUIRE(window.getMetalLayer() == nullptr);
        REQUIRE(window.backingScaleFactor() >= 1.0);
        REQUIRE(window.drawableWidth() == static_cast<std::uint32_t>(std::round(320.0 * window.backingScaleFactor())));
        REQUIRE(window.drawableHeight() == static_cast<std::uint32_t>(std::round(200.0 * window.backingScaleFactor())));
        REQUIRE(window.name() == "macOS Platform Window");
        REQUIRE(window.width() == 320u);
        REQUIRE(window.height() == 200u);
        REQUIRE(window.colourDepth() == 32u);
        REQUIRE_FALSE(window.fullScreen());
        REQUIRE_FALSE(window.visible());

        RenderWindow moved{std::move(window)};
        REQUIRE(moved.getHandle() == originalHandle);
        REQUIRE(moved.getViewHandle() != nullptr);
        REQUIRE(window.getHandle() == nullptr);
        REQUIRE(window.getViewHandle() == nullptr);
        REQUIRE(window.getMetalLayer() == nullptr);
        REQUIRE(window.drawableWidth() == 0u);
        REQUIRE(window.drawableHeight() == 0u);
        REQUIRE_FALSE(window.ensureMetalLayer());
        REQUIRE_FALSE(window.visible());
        REQUIRE_FALSE(window.hasFocus());
        window.show();
        window.resize();

        auto metalLayerResult = moved.ensureMetalLayer();
        REQUIRE(metalLayerResult);
        REQUIRE(metalLayerResult.value() != nullptr);
        REQUIRE(moved.getMetalLayer() == metalLayerResult.value());

        // Calling ensureMetalLayer again reuses the existing CAMetalLayer idempotently
        auto metalLayerAgain = moved.ensureMetalLayer();
        REQUIRE(metalLayerAgain);
        REQUIRE(metalLayerAgain.value() == metalLayerResult.value());

        @autoreleasepool
        {
            [static_cast<NSWindow*>(moved.getHandle()) setContentSize:NSMakeSize(480, 270)];
        }
        moved.resize();
        REQUIRE(moved.width() == 480u);
        REQUIRE(moved.height() == 270u);

        @autoreleasepool
        {
            auto* const layer = static_cast<CAMetalLayer*>(moved.getMetalLayer());
            REQUIRE(layer != nil);
            REQUIRE(static_cast<std::uint32_t>(std::round(layer.drawableSize.width)) == moved.drawableWidth());
            REQUIRE(static_cast<std::uint32_t>(std::round(layer.drawableSize.height)) == moved.drawableHeight());
        }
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
                auto wrapped = RenderWindow::attach(static_cast<RenderWindow::WindowHandle>(nsWindow));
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
                auto wrappedView = RenderWindow::attach(static_cast<RenderWindow::WindowHandle>(nsView));
                REQUIRE(wrappedView);
                REQUIRE(wrappedView.value().width() == 80u);
                REQUIRE(wrappedView.value().height() == 60u);
                REQUIRE(wrappedView.value().getViewHandle() == static_cast<RenderWindow::ViewHandle>(nsView));
                REQUIRE(wrappedView.value().visible());
                REQUIRE_FALSE(wrappedView.value().hasFocus());

                auto viewLayer = wrappedView.value().ensureMetalLayer();
                REQUIRE(viewLayer);
                REQUIRE(wrappedView.value().getMetalLayer() == viewLayer.value());
            }
            [nsView release];
        }
    }

    SECTION("Rejects invalid handles, missing monitors, and worker-thread creation")
    {
        auto nullResult = RenderWindow::attach(static_cast<RenderWindow::WindowHandle>(nullptr));
        REQUIRE_FALSE(nullResult);
        REQUIRE_FALSE(resolveViewHandle(nullptr));

        @autoreleasepool
        {
            NSObject* const obj = [[NSObject alloc] init];
            auto invalidObjResult = RenderWindow::attach(static_cast<RenderWindow::WindowHandle>(obj));
            REQUIRE_FALSE(invalidObjResult);
            REQUIRE_FALSE(resolveViewHandle(static_cast<RenderWindow::WindowHandle>(obj)));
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

    SECTION("Closing an owned window releases the handle while attached windows remain intact")
    {
        RenderWindow::Config config;
        config.windowName = "macOS Close Test";
        config.width = 240u;
        config.height = 160u;
        config.visible = false;

        auto ownedResult = RenderWindow::create(config);
        REQUIRE(ownedResult);
        RenderWindow owned(std::move(ownedResult).value());
        REQUIRE(owned.ownsHandle());
        REQUIRE(owned.getHandle() != nullptr);

        owned.close();
        REQUIRE_FALSE(owned.ownsHandle());
        REQUIRE(owned.getHandle() == nullptr);
        owned.close();
        REQUIRE(owned.getHandle() == nullptr);

        // Externally attached window must not release or clear the borrowed handle on close().
        auto hostResult = RenderWindow::create(config);
        REQUIRE(hostResult);
        RenderWindow host(std::move(hostResult).value());
        auto const hostHandle = host.getHandle();

        auto attachedResult = RenderWindow::attach(hostHandle);
        REQUIRE(attachedResult);
        RenderWindow attached(std::move(attachedResult).value());
        REQUIRE_FALSE(attached.ownsHandle());

        attached.close();
        REQUIRE(attached.getHandle() == hostHandle);

        // Native NSWindow close notification through WindowLoop triggers close() on owned windows.
        auto loopWindowResult = RenderWindow::create(config);
        REQUIRE(loopWindowResult);
        RenderWindow loopWindow(std::move(loopWindowResult).value());
        auto* const nsWindow = static_cast<NSWindow*>(loopWindow.getHandle());
        REQUIRE(nsWindow != nil);

        gfx::WindowLoop loop;
        REQUIRE(loop.addWindow(loopWindow));
        [nsWindow close];
        REQUIRE_FALSE(loop.pollEvents());
        REQUIRE(loop.empty());
        REQUIRE(loopWindow.getHandle() == nullptr);
    }
}

} // namespace morpheus::gfx::macos
