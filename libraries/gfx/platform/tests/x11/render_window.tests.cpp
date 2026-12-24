#include "morpheus/gfx/platform/concepts/render_window.hpp"
#include "morpheus/gfx/platform/monitor.hpp"
#include "morpheus/gfx/platform/window_loop.hpp"
#include "morpheus/gfx/platform/x11/primitives.hpp"
#include "morpheus/gfx/platform/x11/render_window.hpp"

#include <boost/scope/scope_exit.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string_view>
#include <type_traits>
#include <utility>

#include <X11/Xlib.h>

namespace morpheus::gfx::x11
{

TEST_CASE("Ensure move construction of a x11 render window", "[morpheus.gfx.x11.render_window.construct.move]")
{
    STATIC_REQUIRE(gfx::concepts::RenderWindow<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<RenderWindow>);
    STATIC_REQUIRE(std::is_nothrow_destructible_v<RenderWindow>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<RenderWindow&&, RenderWindow>);

    RenderWindow::Config config;
    config.visible = false;

    auto result = RenderWindow::create(config);
    if (std::getenv("DISPLAY") != nullptr)
    {
        INFO("RenderWindow::create error: " << (result.has_value() ? std::string_view{} : std::string_view{result.error()}));
        REQUIRE(result.has_value());
    }

    if (result.has_value())
    {
        RenderWindow window(std::move(result).value());
        auto const originalHandle = window.getHandle();
        REQUIRE(originalHandle != RenderWindow::WindowHandle{});
        REQUIRE(window.getDisplay() != nullptr);
        REQUIRE(window.name() == config.windowName);
        REQUIRE(!window.fullScreen());
        REQUIRE(window.width() == config.width);
        REQUIRE(window.height() == config.height);
        REQUIRE(window.colourDepth() == config.colourDepth);
        REQUIRE(window.startX() == config.startX);
        REQUIRE(window.startY() == config.startY);
        REQUIRE(window.backingScaleFactor() >= 1.0);
        REQUIRE(window.drawableWidth() == config.width);
        REQUIRE(window.drawableHeight() == config.height);
        (void)window.refreshRate();
        (void)window.monitor();
        REQUIRE_FALSE(window.visible());
        (void)window.hasFocus();

        window.resize();
        window.show();
        XSync(window.getDisplay(), False);
        REQUIRE(window.visible());

        RenderWindow newWindow(std::move(window));
        REQUIRE(newWindow.getHandle() == originalHandle);
        REQUIRE(window.getHandle() == RenderWindow::WindowHandle{});
        REQUIRE(window.getDisplay() == nullptr);
        REQUIRE_FALSE(window.visible());
        REQUIRE_FALSE(window.hasFocus());
        REQUIRE(window.drawableWidth() == 0u);
        REQUIRE(window.drawableHeight() == 0u);
        window.show();
        window.resize();

        REQUIRE(!newWindow.fullScreen());
        REQUIRE(newWindow.width() == config.width);
        REQUIRE(newWindow.height() == config.height);
        REQUIRE(newWindow.colourDepth() == config.colourDepth);

        auto& selfRef = newWindow;
        newWindow = std::move(selfRef);
        REQUIRE(newWindow.getHandle() == originalHandle);

        auto secondResult = RenderWindow::create(config);
        INFO("Second RenderWindow::create error: " << (secondResult.has_value() ? std::string_view{} : std::string_view{secondResult.error()}));
        REQUIRE(secondResult.has_value());
        auto const secondHandle = secondResult->getHandle();
        newWindow = std::move(secondResult).value();
        REQUIRE(newWindow.getHandle() == secondHandle);
        REQUIRE(newWindow.getDisplay() != nullptr);
    }
}

TEST_CASE("Wrap an external X11 window handle without taking ownership", "[morpheus.gfx.x11.render_window.external]")
{
    auto const nullHandleOnlyResult = RenderWindow::attach(RenderWindow::WindowHandle{});
    REQUIRE_FALSE(nullHandleOnlyResult.has_value());
    REQUIRE_FALSE(nullHandleOnlyResult.error().empty());

    auto const nullDisplayResult = RenderWindow::attach(nullptr, RenderWindow::WindowHandle{1ul});
    REQUIRE_FALSE(nullDisplayResult.has_value());
    REQUIRE_FALSE(nullDisplayResult.error().empty());

    if (std::getenv("DISPLAY") == nullptr)
    {
        return; // LCOV_EXCL_LINE
    }

    auto const bogusHandleOnlyResult = RenderWindow::attach(RenderWindow::WindowHandle{0x7FFFFFFFul});
    REQUIRE_FALSE(bogusHandleOnlyResult.has_value());
    REQUIRE_FALSE(bogusHandleOnlyResult.error().empty());

    RenderWindow::Config ownerConfig;
    ownerConfig.windowName = "Owned X11 Host Window";
    ownerConfig.width = 320u;
    ownerConfig.height = 240u;
    ownerConfig.visible = false;

    auto ownerResult = RenderWindow::create(ownerConfig);
    INFO("Owner RenderWindow::create error: " << (ownerResult.has_value() ? std::string_view{} : std::string_view{ownerResult.error()}));
    REQUIRE(ownerResult.has_value());
    auto& owner = ownerResult.value();

    auto const zeroHandleResult = RenderWindow::attach(owner.getDisplay(), RenderWindow::WindowHandle{});
    REQUIRE_FALSE(zeroHandleResult.has_value());
    REQUIRE_FALSE(zeroHandleResult.error().empty());

    auto const bogusHandleResult = RenderWindow::attach(owner.getDisplay(), RenderWindow::WindowHandle{0x7FFFFFFFul});
    REQUIRE_FALSE(bogusHandleResult.has_value());
    REQUIRE_FALSE(bogusHandleResult.error().empty());

    // 1. Wrap by WindowHandle alone (opens an internal owned Display connection, does not own the Window).
    {
        XSync(owner.getDisplay(), False);
        auto wrappedResult = RenderWindow::attach(owner.getHandle());
        INFO("Wrapped by handle RenderWindow::attach error: " << (wrappedResult.has_value() ? std::string_view{} : std::string_view{wrappedResult.error()}));
        REQUIRE(wrappedResult.has_value());

        auto& wrapped = wrappedResult.value();
        REQUIRE(wrapped.getDisplay() != nullptr);
        REQUIRE(wrapped.getDisplay() != owner.getDisplay());
        REQUIRE(wrapped.getHandle() == owner.getHandle());
        REQUIRE(wrapped.name() == ownerConfig.windowName);
        REQUIRE(wrapped.startX() == owner.startX());
        REQUIRE(wrapped.startY() == owner.startY());
        REQUIRE(wrapped.width() == ownerConfig.width);
        REQUIRE(wrapped.height() == ownerConfig.height);
        REQUIRE(wrapped.drawableWidth() == ownerConfig.width);
        REQUIRE(wrapped.drawableHeight() == ownerConfig.height);

        RenderWindow movedWrapped(std::move(wrapped));
        REQUIRE(movedWrapped.getDisplay() != nullptr);
        REQUIRE(movedWrapped.getHandle() == owner.getHandle());
        REQUIRE(wrapped.getDisplay() == nullptr);
        REQUIRE(wrapped.getHandle() == RenderWindow::WindowHandle{});

        XResizeWindow(owner.getDisplay(), owner.getHandle(), 360u, 220u);
        XSync(owner.getDisplay(), False);
        movedWrapped.resize();
        REQUIRE(movedWrapped.startX() == owner.startX());
        REQUIRE(movedWrapped.startY() == owner.startY());
        REQUIRE(movedWrapped.width() == 360u);
        REQUIRE(movedWrapped.height() == 220u);
    }

    // Restore owner dimensions before testing borrowed Display* + WindowHandle wrapping.
    XResizeWindow(owner.getDisplay(), owner.getHandle(), ownerConfig.width, ownerConfig.height);
    XSync(owner.getDisplay(), False);

    // 2. Wrap by borrowed Display* + WindowHandle (owns neither).
    {
        auto wrappedResult = RenderWindow::attach(owner.getDisplay(), owner.getHandle());
        INFO("Wrapped RenderWindow::attach error: " << (wrappedResult.has_value() ? std::string_view{} : std::string_view{wrappedResult.error()}));
        REQUIRE(wrappedResult.has_value());

        auto& wrapped = wrappedResult.value();
        REQUIRE(wrapped.getDisplay() == owner.getDisplay());
        REQUIRE(wrapped.getHandle() == owner.getHandle());
        REQUIRE(wrapped.name() == ownerConfig.windowName);
        REQUIRE(wrapped.width() == ownerConfig.width);
        REQUIRE(wrapped.height() == ownerConfig.height);
        REQUIRE(wrapped.drawableWidth() == ownerConfig.width);
        REQUIRE(wrapped.drawableHeight() == ownerConfig.height);

        RenderWindow movedWrapped(std::move(wrapped));
        REQUIRE(movedWrapped.getDisplay() == owner.getDisplay());
        REQUIRE(movedWrapped.getHandle() == owner.getHandle());
        REQUIRE(wrapped.getDisplay() == nullptr);
        REQUIRE(wrapped.getHandle() == RenderWindow::WindowHandle{});
    }

    // Destroying the non-owning wrapper must leave the host X11 window and display intact.
    owner.resize();
    REQUIRE(owner.getDisplay() != nullptr);
    REQUIRE(owner.getHandle() != RenderWindow::WindowHandle{});
    REQUIRE(owner.width() == ownerConfig.width);
    REQUIRE(owner.height() == ownerConfig.height);
}

TEST_CASE("ScopedXErrorHandler supports nested and sequential scopes and restores prior handler", "[morpheus.gfx.x11.error_handler]")
{
    if (std::getenv("DISPLAY") == nullptr)
    {
        return; // LCOV_EXCL_LINE
    }

    auto displayResult = makeDisplay();
    REQUIRE(displayResult.has_value());
    auto* const rawDisplay = displayResult.value().get();

    static int sentinelCalls = 0;
    sentinelCalls = 0;
    auto const sentinelHandler = +[](::Display* /*display*/, ::XErrorEvent* /*event*/) -> int
    {
        ++sentinelCalls;
        return 0;
    };
    auto const originalHandler = XSetErrorHandler(sentinelHandler);
    auto const restoreOriginalHandler = boost::scope::make_scope_exit([originalHandler]() noexcept { XSetErrorHandler(originalHandler); });

    {
        ScopedXErrorHandler outer(rawDisplay);
        {
            auto const bogusResult = RenderWindow::attach(rawDisplay, RenderWindow::WindowHandle{0x7FFFFFFFul});
            REQUIRE_FALSE(bogusResult.has_value());
            REQUIRE_FALSE(bogusResult.error().empty());
        }
        REQUIRE_FALSE(outer.syncAndCheck());
    }

    // Exiting the outermost scope must restore the sentinel handler installed before it.
    auto const afterOuter = XSetErrorHandler(sentinelHandler);
    REQUIRE(afterOuter == sentinelHandler);
    REQUIRE(sentinelCalls == 0);

    // Sequential scopes must continue capturing errors and restoring the previous handler.
    {
        ScopedXErrorHandler sequential(rawDisplay);
        XWindowAttributes attrs{};
        (void)XGetWindowAttributes(rawDisplay, RenderWindow::WindowHandle{0x7FFFFFFFul}, &attrs);
        REQUIRE(sequential.syncAndCheck());
        REQUIRE_FALSE(sequential.describeOrDefault("fallback").empty());
    }

    // Confirm the restored sentinel handler actually receives subsequent X11 errors once the scope exits.
    XWindowAttributes attrs{};
    (void)XGetWindowAttributes(rawDisplay, RenderWindow::WindowHandle{0x7FFFFFFFul}, &attrs);
    XSync(rawDisplay, False);
    REQUIRE(sentinelCalls == 1);

    auto const afterSequential = XSetErrorHandler(originalHandler);
    REQUIRE(afterSequential == sentinelHandler);
}

TEST_CASE("Shared-display WindowLoop filters queued events by wrapped window", "[morpheus.gfx.x11.window_loop.events]")
{
    if (std::getenv("DISPLAY") == nullptr)
    {
        return; // LCOV_EXCL_LINE
    }

    auto displayResult = makeDisplay();
    REQUIRE(displayResult.has_value());
    auto displayPtr = std::move(displayResult).value();
    auto* const rawDisplay = displayPtr.get();
    int const screen = DefaultScreen(rawDisplay);

    ::Window const rawWindowA =
        XCreateSimpleWindow(rawDisplay, RootWindow(rawDisplay, screen), 0, 0, 128u, 96u, 1u, BlackPixel(rawDisplay, screen), WhitePixel(rawDisplay, screen));
    REQUIRE(rawWindowA != None);
    WindowPtr ownedWindowA(rawWindowA, detail::XDestroyWindowDispatch(rawDisplay));

    ::Window const rawWindowB =
        XCreateSimpleWindow(rawDisplay, RootWindow(rawDisplay, screen), 0, 0, 128u, 96u, 1u, BlackPixel(rawDisplay, screen), WhitePixel(rawDisplay, screen));
    REQUIRE(rawWindowB != None);
    WindowPtr ownedWindowB(rawWindowB, detail::XDestroyWindowDispatch(rawDisplay));
    XSync(rawDisplay, False);

    auto wrappedAResult = RenderWindow::attach(rawDisplay, rawWindowA);
    REQUIRE(wrappedAResult.has_value());
    auto wrappedBResult = RenderWindow::attach(rawDisplay, rawWindowB);
    REQUIRE(wrappedBResult.has_value());

    Atom const wmProtocols = XInternAtom(rawDisplay, "WM_PROTOCOLS", False);
    Atom const wmDeleteWindow = XInternAtom(rawDisplay, "WM_DELETE_WINDOW", False);
    REQUIRE(wmDeleteWindow != None);

    XEvent closeEventA{};
    closeEventA.type = ClientMessage;
    closeEventA.xclient.display = rawDisplay;
    closeEventA.xclient.window = rawWindowA;
    closeEventA.xclient.message_type = wmProtocols;
    closeEventA.xclient.format = 32;
    closeEventA.xclient.data.l[0] = static_cast<long>(wmDeleteWindow);

    XEvent closeEventB{};
    closeEventB.type = ClientMessage;
    closeEventB.xclient.display = rawDisplay;
    closeEventB.xclient.window = rawWindowB;
    closeEventB.xclient.message_type = wmProtocols;
    closeEventB.xclient.format = 32;
    closeEventB.xclient.data.l[0] = static_cast<long>(wmDeleteWindow);

    // Push A then B so B's close event sits ahead of A's in the shared display queue.
    XPutBackEvent(rawDisplay, &closeEventA);
    XPutBackEvent(rawDisplay, &closeEventB);

    // WindowLoop for A must leave B's close event queued and exit when it consumes A's close event.
    {
        gfx::WindowLoop loopA;
        REQUIRE(loopA.addWindow(wrappedAResult.value()));
        loopA.run();
    }
    REQUIRE(XPending(rawDisplay) >= 1);

    // WindowLoop for B must still receive B's queued close event and exit immediately.
    {
        gfx::WindowLoop loopB;
        REQUIRE(loopB.addWindow(wrappedBResult.value()));
        loopB.run();
    }

    // Shared-display multi-window WindowLoop handles ConfigureNotify and DestroyNotify for both windows.
    {
        XEvent configEventA{};
        configEventA.type = ConfigureNotify;
        configEventA.xconfigure.display = rawDisplay;
        configEventA.xconfigure.event = rawWindowA;
        configEventA.xconfigure.window = rawWindowA;
        configEventA.xconfigure.width = 128;
        configEventA.xconfigure.height = 96;

        XEvent destroyEventA{};
        destroyEventA.type = DestroyNotify;
        destroyEventA.xdestroywindow.display = rawDisplay;
        destroyEventA.xdestroywindow.event = rawWindowA;
        destroyEventA.xdestroywindow.window = rawWindowA;

        XEvent destroyEventB{};
        destroyEventB.type = DestroyNotify;
        destroyEventB.xdestroywindow.display = rawDisplay;
        destroyEventB.xdestroywindow.event = rawWindowB;
        destroyEventB.xdestroywindow.window = rawWindowB;

        XPutBackEvent(rawDisplay, &destroyEventB);
        XPutBackEvent(rawDisplay, &destroyEventA);
        XPutBackEvent(rawDisplay, &configEventA);

        gfx::WindowLoop sharedLoop;
        REQUIRE(sharedLoop.addWindow(wrappedAResult.value()));
        REQUIRE(sharedLoop.addWindow(wrappedBResult.value()));
        sharedLoop.run();
        REQUIRE(sharedLoop.empty());
    }
}

TEST_CASE("WindowLoop completes WM_DELETE_WINDOW close requests according to X11 window ownership", "[morpheus.gfx.x11.window_loop.close]")
{
    if (std::getenv("DISPLAY") == nullptr)
    {
        return; // LCOV_EXCL_LINE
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

    SECTION("Owned windows: WM_DELETE_WINDOW destroys the closed window immediately while other tracked windows stay open")
    {
        RenderWindow::Config config;
        config.width = 200u;
        config.height = 150u;
        config.visible = false;

        auto ownedAResult = RenderWindow::create(config);
        REQUIRE(ownedAResult.has_value());
        auto ownedBResult = RenderWindow::create(config);
        REQUIRE(ownedBResult.has_value());

        auto& ownedA = ownedAResult.value();
        auto& ownedB = ownedBResult.value();
        auto* const displayA = ownedA.getDisplay();
        auto const handleA = ownedA.getHandle();
        auto* const displayB = ownedB.getDisplay();
        auto const handleB = ownedB.getHandle();
        REQUIRE(displayA != nullptr);
        REQUIRE(handleA != RenderWindow::WindowHandle{});
        REQUIRE(displayB != nullptr);
        REQUIRE(handleB != RenderWindow::WindowHandle{});

        // Created windows advertise WM_DELETE_WINDOW in WM_PROTOCOLS.
        {
            Atom const wmDeleteWindow = XInternAtom(displayA, "WM_DELETE_WINDOW", False);
            Atom* protocols = nullptr;
            int protocolCount = 0;
            REQUIRE(XGetWMProtocols(displayA, handleA, &protocols, &protocolCount) != 0);
            XFreePtr<Atom> const protocolsGuard(protocols);
            bool hasDeleteProtocol = false;
            for (int i = 0; i < protocolCount; ++i)
            {
                if (protocols[i] == wmDeleteWindow)
                {
                    hasDeleteProtocol = true;
                    break;
                }
            }
            REQUIRE(hasDeleteProtocol);
        }

        gfx::WindowLoop loop;
        REQUIRE(loop.addWindow(ownedA));
        REQUIRE(loop.addWindow(ownedB));
        REQUIRE(loop.windowCount() == 2u);

        queueDeleteMessage(displayA, handleA);
        REQUIRE(loop.pollEvents());
        REQUIRE(loop.windowCount() == 1u);
        REQUIRE(ownedA.getHandle() == RenderWindow::WindowHandle{});
        REQUIRE(ownedA.getDisplay() == displayA);
        REQUIRE(ownedB.getHandle() == handleB);
        REQUIRE_FALSE(loop.addWindow(ownedA));

        // The native X11 window for ownedA must already be destroyed on the server.
        {
            ScopedXErrorHandler errorHandler(displayA);
            XWindowAttributes attrs{};
            (void)XGetWindowAttributes(displayA, handleA, &attrs);
            REQUIRE(errorHandler.syncAndCheck());
        }

        // Calling close() again on an already-closed owned window is a safe no-op.
        ownedA.close();

        // Closing the remaining window exits run() and destroys its native handle.
        queueDeleteMessage(displayB, handleB);
        loop.run();
        REQUIRE(loop.empty());
        REQUIRE(ownedB.getHandle() == RenderWindow::WindowHandle{});
        {
            ScopedXErrorHandler errorHandler(displayB);
            XWindowAttributes attrs{};
            (void)XGetWindowAttributes(displayB, handleB, &attrs);
            REQUIRE(errorHandler.syncAndCheck());
        }
    }

    SECTION("Externally attached windows: WM_DELETE_WINDOW detaches from the loop without destroying the borrowed handle")
    {
        RenderWindow::Config hostConfig;
        hostConfig.width = 180u;
        hostConfig.height = 120u;
        hostConfig.visible = false;

        auto hostResult = RenderWindow::create(hostConfig);
        REQUIRE(hostResult.has_value());
        auto& host = hostResult.value();
        XSync(host.getDisplay(), False);

        auto attachedResult = RenderWindow::attach(host.getDisplay(), host.getHandle());
        REQUIRE(attachedResult.has_value());
        auto& attached = attachedResult.value();

        gfx::WindowLoop loop;
        REQUIRE(loop.addWindow(attached));
        queueDeleteMessage(host.getDisplay(), host.getHandle());
        loop.run();
        REQUIRE(loop.empty());

        REQUIRE(attached.getHandle() == host.getHandle());
        attached.close();
        REQUIRE(attached.getHandle() == host.getHandle());

        // The borrowed native X11 window must still be alive for its external owner.
        {
            ScopedXErrorHandler errorHandler(host.getDisplay());
            XWindowAttributes attrs{};
            REQUIRE(XGetWindowAttributes(host.getDisplay(), host.getHandle(), &attrs) != 0);
            REQUIRE_FALSE(errorHandler.syncAndCheck());
        }
    }

    SECTION("Owned window destroyed externally: DestroyNotify releases ownership without double-destroying on teardown")
    {
        RenderWindow::Config config;
        config.width = 160u;
        config.height = 120u;
        config.visible = false;

        auto ownedResult = RenderWindow::create(config);
        REQUIRE(ownedResult.has_value());
        auto& owned = ownedResult.value();

        gfx::WindowLoop loop;
        REQUIRE(loop.addWindow(owned));

        XDestroyWindow(owned.getDisplay(), owned.getHandle());
        XSync(owned.getDisplay(), False);

        loop.run();
        REQUIRE(loop.empty());
        REQUIRE(owned.getHandle() == RenderWindow::WindowHandle{});
    }

    SECTION("Closing an owned window directly still allows immediate removal from WindowLoop by registration identity")
    {
        RenderWindow::Config config;
        config.width = 160u;
        config.height = 120u;
        config.visible = false;

        auto ownedResult = RenderWindow::create(config);
        REQUIRE(ownedResult.has_value());
        auto& owned = ownedResult.value();

        gfx::WindowLoop loop;
        REQUIRE(loop.addWindow(owned));
        owned.close();
        REQUIRE(owned.getHandle() == RenderWindow::WindowHandle{});
        REQUIRE(loop.removeWindow(owned));
        REQUIRE(loop.empty());
    }

    SECTION("Native destruction preceding WM_DELETE_WINDOW dispatch completes without triggering a BadWindow abort")
    {
        RenderWindow::Config config;
        config.width = 160u;
        config.height = 120u;
        config.visible = false;

        auto ownedResult = RenderWindow::create(config);
        REQUIRE(ownedResult.has_value());
        auto& owned = ownedResult.value();
        auto* const display = owned.getDisplay();
        auto const handle = owned.getHandle();

        gfx::WindowLoop loop;
        REQUIRE(loop.addWindow(owned));

        XDestroyWindow(display, handle);
        XSync(display, False);
        queueDeleteMessage(display, handle);

        loop.run();
        REQUIRE(loop.empty());
        REQUIRE(owned.getHandle() == RenderWindow::WindowHandle{});
    }

    SECTION("Querying visible() or resize() on an attached window after host destruction fails safely without BadWindow abort")
    {
        auto hostDisplayResult = makeDisplay();
        REQUIRE(hostDisplayResult.has_value());
        auto hostDisplay = std::move(hostDisplayResult).value();
        int const screen = DefaultScreen(hostDisplay.get());

        ::Window const rawWindow = XCreateSimpleWindow(hostDisplay.get(),
                                                       RootWindow(hostDisplay.get(), screen),
                                                       0,
                                                       0,
                                                       160u,
                                                       120u,
                                                       1u,
                                                       BlackPixel(hostDisplay.get(), screen),
                                                       WhitePixel(hostDisplay.get(), screen));
        REQUIRE(rawWindow != None);
        XSync(hostDisplay.get(), False);

        auto attachedResult = RenderWindow::attach(rawWindow);
        REQUIRE(attachedResult.has_value());
        auto& attached = attachedResult.value();

        XDestroyWindow(hostDisplay.get(), rawWindow);
        XSync(hostDisplay.get(), False);

        REQUIRE_FALSE(attached.visible());
        attached.resize();
        REQUIRE(attached.width() == 160u);
        REQUIRE(attached.height() == 120u);
    }

    SECTION("resize() translates child window coordinates relative to root and accounts for border width")
    {
        auto hostDisplayResult = makeDisplay();
        REQUIRE(hostDisplayResult.has_value());
        auto hostDisplay = std::move(hostDisplayResult).value();
        auto* const rawDisplay = hostDisplay.get();
        int const screen = DefaultScreen(rawDisplay);

        constexpr int parentX = 50;
        constexpr int parentY = 60;
        ::Window const parentWindow = XCreateSimpleWindow(rawDisplay,
                                                          RootWindow(rawDisplay, screen),
                                                          parentX,
                                                          parentY,
                                                          300u,
                                                          240u,
                                                          0u,
                                                          BlackPixel(rawDisplay, screen),
                                                          WhitePixel(rawDisplay, screen));
        REQUIRE(parentWindow != None);
        WindowPtr ownedParent(parentWindow, detail::XDestroyWindowDispatch(rawDisplay));

        constexpr int initialChildX = 20;
        constexpr int initialChildY = 30;
        constexpr unsigned int borderWidth = 4u;
        ::Window const childWindow = XCreateSimpleWindow(rawDisplay,
                                                         parentWindow,
                                                         initialChildX,
                                                         initialChildY,
                                                         160u,
                                                         120u,
                                                         borderWidth,
                                                         BlackPixel(rawDisplay, screen),
                                                         WhitePixel(rawDisplay, screen));
        REQUIRE(childWindow != None);
        WindowPtr ownedChild(childWindow, detail::XDestroyWindowDispatch(rawDisplay));
        XSync(rawDisplay, False);

        RenderWindow::Config attachConfig;
        attachConfig.monitor = gfx::Monitor{"Fallback", 0, 0, 1920, 1080, true};
        auto attachedResult = RenderWindow::attach(rawDisplay, childWindow, attachConfig);
        REQUIRE(attachedResult.has_value());
        auto& attached = attachedResult.value();
        REQUIRE(attached.monitor().has_value());

        constexpr int movedChildX = 24;
        constexpr int movedChildY = 36;
        XMoveResizeWindow(rawDisplay, childWindow, movedChildX, movedChildY, 180u, 140u);
        XSync(rawDisplay, False);

        attached.resize();
        auto const maxCoord = static_cast<int>(std::numeric_limits<std::uint16_t>::max());
        auto const expectedX = static_cast<std::uint16_t>(std::clamp(parentX + movedChildX - static_cast<int>(attached.monitor()->startX()), 0, maxCoord));
        auto const expectedY = static_cast<std::uint16_t>(std::clamp(parentY + movedChildY - static_cast<int>(attached.monitor()->startY()), 0, maxCoord));
        REQUIRE(attached.startX() == expectedX);
        REQUIRE(attached.startY() == expectedY);
        REQUIRE(attached.width() == 180u);
        REQUIRE(attached.height() == 140u);
    }
}

} // namespace morpheus::gfx::x11
