#include "morpheus/gfx/platform/os.hpp"
#include "morpheus/gfx/platform/window_loop.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <type_traits>
#include <utility>

namespace morpheus::gfx
{

TEST_CASE("WindowLoop traits and empty lifecycle", "[morpheus.gfx.window_loop]")
{
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<WindowLoop>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<WindowLoop>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<WindowLoop>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<WindowLoop>);

    WindowLoop loop;
    REQUIRE(loop.empty());
    REQUIRE(loop.windowCount() == 0u);
    REQUIRE_FALSE(loop.isRunning());
    REQUIRE_FALSE(loop.pollEvents());
    loop.run();
    loop.stop();
    loop.clear();

    WindowLoop moved(std::move(loop));
    REQUIRE(moved.empty());
    WindowLoop assigned;
    assigned = std::move(moved);
    REQUIRE(assigned.empty());
}

TEST_CASE("WindowLoop manages multiple windows and per-window update callbacks", "[morpheus.gfx.window_loop.multi]")
{
#if (MORPHEUS_BUILD_PLATFORM == MORPHEUS_TARGET_PLATFORM_LINUX)
    if (std::getenv("DISPLAY") == nullptr)
    {
        SKIP("X11 DISPLAY is unavailable"); // LCOV_EXCL_LINE
    }
#endif

    os::RenderWindow::Config configA;
    configA.windowName = "WindowLoop Primary";
    configA.width = 240u;
    configA.height = 160u;
    configA.visible = false;
    configA.fullScreen = false;

    os::RenderWindow::Config configB;
    configB.windowName = "WindowLoop Secondary";
    configB.width = 200u;
    configB.height = 140u;
    configB.visible = false;
    configB.fullScreen = false;

    auto winAResult = os::RenderWindow::create(configA);
    REQUIRE(winAResult.has_value());
    auto winBResult = os::RenderWindow::create(configB);
    REQUIRE(winBResult.has_value());

    os::RenderWindow winA(std::move(winAResult).value());
    os::RenderWindow winB(std::move(winBResult).value());

    WindowLoop loop;
    int updatesA = 0;
    int updatesB = 0;

    REQUIRE(loop.addWindow(winA, [&] { ++updatesA; }));
    REQUIRE_FALSE(loop.addWindow(winA)); // Duplicate handle is rejected
    REQUIRE(loop.addWindow(winB, [&] { ++updatesB; }));
    REQUIRE(loop.windowCount() == 2u);
    REQUIRE_FALSE(loop.empty());

    REQUIRE(loop.pollEvents());
    REQUIRE(updatesA == 1);
    REQUIRE(updatesB == 1);

    // Removing one window leaves the other active
    REQUIRE(loop.removeWindow(winA));
    REQUIRE_FALSE(loop.removeWindow(winA));
    REQUIRE(loop.windowCount() == 1u);

    REQUIRE(loop.pollEvents());
    REQUIRE(updatesA == 1);
    REQUIRE(updatesB == 2);

    // Removing a window from inside its own update callback does not skip the next window
    {
        WindowLoop selfRemoveLoop;
        int selfUpdatesA = 0;
        int selfUpdatesB = 0;
        REQUIRE(selfRemoveLoop.addWindow(winA,
                                         [&]
                                         {
                                             ++selfUpdatesA;
                                             REQUIRE(selfRemoveLoop.removeWindow(winA));
                                         }));
        REQUIRE(selfRemoveLoop.addWindow(winB, [&] { ++selfUpdatesB; }));
        REQUIRE(selfRemoveLoop.pollEvents());
        REQUIRE(selfUpdatesA == 1);
        REQUIRE(selfUpdatesB == 1);
        REQUIRE(selfRemoveLoop.windowCount() == 1u);
    }

    // Calling stop() inside an update callback exits run() cleanly
    WindowLoop runLoop;
    int runTicksA = 0;
    int runTicksB = 0;
    REQUIRE(runLoop.addWindow(winA, [&] { ++runTicksA; }));
    REQUIRE(runLoop.addWindow(winB,
                              [&]
                              {
                                  ++runTicksB;
                                  if (runTicksB >= 3)
                                  {
                                      runLoop.stop();
                                  }
                              }));
    runLoop.run();
    REQUIRE_FALSE(runLoop.isRunning());
    REQUIRE(runTicksA >= 3);
    REQUIRE(runTicksB == 3);

    runLoop.clear();
    REQUIRE(runLoop.empty());
    REQUIRE(runLoop.windowCount() == 0u);

    // Mutable by-value state in a callback must persist across loop iterations
    {
        WindowLoop statefulLoop;
        int observedTicks = 0;
        REQUIRE(statefulLoop.addWindow(winA,
                                       [&statefulLoop, &observedTicks, ticks = 0]() mutable
                                       {
                                           ++ticks;
                                           observedTicks = ticks;
                                           if (ticks >= 3)
                                           {
                                               statefulLoop.stop();
                                           }
                                       }));
        statefulLoop.run();
        REQUIRE(observedTicks == 3);
    }

    // Moved-from windows have null native handles and are rejected cleanly
    os::RenderWindow movedFrom(std::move(winA));
    REQUIRE_FALSE(runLoop.addWindow(winA));
    REQUIRE_FALSE(runLoop.removeWindow(winA));
    REQUIRE(runLoop.empty());
}

} // namespace morpheus::gfx
